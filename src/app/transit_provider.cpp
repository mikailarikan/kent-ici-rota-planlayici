#include "transit_provider.hpp"
#include <algorithm>

namespace rotaist::app {
namespace {

MapPoint point_of(const transit::Station& s) {
    return MapPoint{s.point.lat, s.point.lon};
}

void append_unique(std::vector<MapPoint>& out, const MapPoint& p) {
    if (out.empty() || out.back().x != p.x || out.back().y != p.y) out.push_back(p);
}

void append_shape(std::vector<MapPoint>& out, const transit::Edge& e, int travel_from) {
    const bool forward = travel_from == e.from;
    if (forward) {
        for (const geo::GeoPoint& p : e.shape) append_unique(out, MapPoint{p.lat, p.lon});
    } else {
        for (auto it = e.shape.rbegin(); it != e.shape.rend(); ++it)
            append_unique(out, MapPoint{it->lat, it->lon});
    }
}

} // namespace

TransitRouteProvider::TransitRouteProvider(const transit::TransitGraph& graph, std::string load_error)
    : graph_(graph), ready_(!graph.stations.empty()), error_(std::move(load_error)) {
    if (!ready_ && error_.empty())
        error_ = "Gerçek ağ MVP verisi yüklenemedi (data/transit/mvp.json + route_shapes.geojson).";
}

PlaceInfo TransitRouteProvider::place(int index) const {
    PlaceInfo p;
    if (index < 0 || index >= static_cast<int>(graph_.stations.size())) return p;
    const transit::Station& s = graph_.stations[index];
    p.index = index;
    p.id = s.id;
    p.name = s.name;
    p.line = s.line;
    p.mode = s.mode;
    p.district = s.district;
    p.lines.push_back(s.line);
    p.has_geo = true;
    p.geo = s.point;
    return p;
}

std::vector<SearchHit> TransitRouteProvider::search(const std::string& query,
                                                    std::size_t limit) const {
    std::vector<SearchHit> out;
    if (!ready_) return out;
    for (const transit::SearchHit& h : graph_.search(query, limit))
        out.push_back(SearchHit{h.station, h.score, h.kind});
    return out;
}

RouteResult TransitRouteProvider::convert(const transit::Route& r, QueryMode mode) const {
    RouteResult out;
    out.profile = Profile::Real;
    out.found = r.found;
    if (!out.found) {
        out.error = "Bu sınırlı gerçek ağda bağlantı bulunamadı. "
                    "M2/M3/M5, otobüs ve vapur kapsam dışıdır.";
        return out;
    }

    out.ride_segments = r.ride_segments;
    out.transfers = r.transfers;
    out.service_point_visits = r.service_point_visits;
    out.unique_named_stations = r.unique_named_stations;
    out.time_known = false;
    out.time_note = "Süre, bekleme, ücret, erişilebilirlik ve canlı sefer bilgisi yok.";

    out.overlay.geographic = true;
    if (!r.steps.empty()) {
        out.overlay.has_start = true;
        out.overlay.has_end = true;
        out.overlay.start = point_of(graph_.stations[r.steps.front().from]);
        out.overlay.end = point_of(graph_.stations[r.steps.back().to]);
        append_unique(out.overlay.route, out.overlay.start);
        append_unique(out.overlay.route, out.overlay.end);
    } else if (r.service_point_visits == 1) {
        // Başlangıç = varış (0 adım).
        out.overlay.has_start = true;
        out.overlay.has_end = true;
        // start/end bilgisi yok; boş bırakılır.
    }

    std::size_t i = 0;
    while (i < r.steps.size()) {
        const transit::Step& first = r.steps[i];
        const transit::Edge& e = graph_.edges[first.edge];
        if (e.kind == "transfer") {
            RouteLeg item;
            item.transfer = true;
            item.from = first.from;
            item.to = first.to;
            item.from_name = graph_.stations[first.from].name;
            item.to_name = graph_.stations[first.to].name;
            item.note = "Aktarma · yürüme süresi ve geometrisi doğrulanmadı";
            item.geometry = LegGeometry::None;
            item.walk_verification = "bağımsız doğrulanmadı";

            OverlayLeg oleg;
            oleg.transfer = true;
            oleg.has_from_to = true;
            oleg.from = point_of(graph_.stations[first.from]);
            oleg.to = point_of(graph_.stations[first.to]);
            out.overlay.transfers.push_back(oleg.from);
            out.overlay.transfers.push_back(oleg.to);

            out.legs.push_back(std::move(item));
            out.overlay.legs.push_back(std::move(oleg));
            ++i;
            continue;
        }

        // Aynı hat üzerindeki ardışık sürüş adımlarını tek bacakta birleştir.
        std::size_t j = i;
        while (j + 1 < r.steps.size()) {
            const transit::Edge& next = graph_.edges[r.steps[j + 1].edge];
            if (next.kind != "ride" || next.line != e.line) break;
            ++j;
        }

        RouteLeg item;
        item.line = e.line;
        item.mode = graph_.stations[first.from].mode;
        item.from = first.from;
        item.to = r.steps[j].to;
        item.from_name = graph_.stations[item.from].name;
        item.to_name = graph_.stations[item.to].name;
        item.ride_segments = static_cast<int>(j - i + 1);
        item.time_known = false;
        item.geometry = LegGeometry::Official;
        item.note = "Süre bilinmiyor · OSM ray geometrisi (ters yön yaklaşık)";
        item.stops.push_back(item.from_name);

        OverlayLeg oleg;
        oleg.line = e.line;
        oleg.geometry = LegGeometry::Official;
        oleg.mode = item.mode;
        oleg.has_from_to = true;
        oleg.from = point_of(graph_.stations[item.from]);
        oleg.to = point_of(graph_.stations[item.to]);

        for (std::size_t k = i; k <= j; ++k) {
            const transit::Step& step = r.steps[k];
            const transit::Edge& ride = graph_.edges[step.edge];
            item.stops.push_back(graph_.stations[step.to].name);
            append_shape(oleg.points, ride, step.from);
            for (const MapPoint& p : oleg.points) append_unique(out.overlay.route, p);
        }

        out.legs.push_back(std::move(item));
        out.overlay.legs.push_back(std::move(oleg));
        i = j + 1;
    }

    // Aynı adlı farklı servis noktaları (Yenikapı, Ayrılık Çeşmesi) ad bazlı
    // sayımda tek görünür; bu yüzden unique_named_stations yalnız yaklaşıktır.
    (void)mode;
    return out;
}

std::vector<RouteResult> TransitRouteProvider::routes(int from, int to,
                                                      const RouteOptions& options) const {
    std::vector<RouteResult> out;
    if (!ready_) {
        RouteResult r;
        r.profile = Profile::Real;
        r.error = error_;
        out.push_back(std::move(r));
        return out;
    }
    if (!supports_mode(options.mode)) {
        RouteResult r;
        r.profile = Profile::Real;
        r.error = "Gerçek MVP yalnızca 'En az durak' ve 'En az aktarma' modlarını destekler. "
                  "Süre/yoğunluk/konfor modları için demo ağına geçin.";
        out.push_back(std::move(r));
        return out;
    }

    const transit::Route selected =
        options.mode == QueryMode::FewestTransfers ? graph_.least_transfers(from, to)
                                                   : graph_.least_stops(from, to);
    out.push_back(convert(selected, options.mode));

    if (selected.found && options.alternatives > 1) {
        const int want = options.alternatives - 1;
        for (const transit::Route& alt :
             graph_.alternative_candidates(from, to, options.mode, selected, want))
            out.push_back(convert(alt, options.mode));
    }
    return out;
}

} // namespace rotaist::app
