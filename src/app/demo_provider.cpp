#include "demo_provider.hpp"
#include <algorithm>
#include <stdexcept>

namespace rotaist::app {
namespace {

std::vector<int> leg_stop_indices(const Network& net, const Leg& leg) {
    std::vector<int> out;
    if (leg.line < 0 || leg.from_stop < 0 || leg.to_stop < 0) return out;
    const Line& ln = net.lines[leg.line];
    int pa = -1, pb = -1;
    for (std::size_t p = 0; p < ln.stop_ids.size(); ++p) {
        int si = net.stop_index_by_id(ln.stop_ids[p]);
        if (si == leg.from_stop) pa = static_cast<int>(p);
        if (si == leg.to_stop) pb = static_cast<int>(p);
    }
    if (pa < 0 || pb < 0) {
        out.push_back(leg.from_stop);
        if (leg.to_stop != leg.from_stop) out.push_back(leg.to_stop);
        return out;
    }
    const int step = pb >= pa ? 1 : -1;
    for (int p = pa;; p += step) {
        out.push_back(net.stop_index_by_id(ln.stop_ids[p]));
        if (p == pb) break;
    }
    return out;
}

std::vector<std::string> names_of(const Network& net, const std::vector<int>& indices) {
    std::vector<std::string> out;
    out.reserve(indices.size());
    for (int i : indices)
        if (i >= 0 && i < static_cast<int>(net.stops.size())) out.push_back(net.stops[i].name);
    return out;
}

} // namespace

DemoRouteProvider::DemoRouteProvider(Network& net)
    : net_(net), search_(net), planner_(net), ready_(!net.stops.empty()) {
    if (!ready_) error_ = "Demo ağı yüklenemedi (data/stops.csv ve data/lines.json).";
}

PlaceInfo DemoRouteProvider::place(int index) const {
    PlaceInfo p;
    if (index < 0 || index >= static_cast<int>(net_.stops.size())) return p;
    const Stop& s = net_.stops[index];
    p.index = index;
    p.id = std::to_string(s.id);
    p.name = s.name;
    p.district = s.district;
    if (index < static_cast<int>(net_.stop_lines.size()))
        for (int li : net_.stop_lines[index]) {
            if (li < 0 || li >= static_cast<int>(net_.lines.size())) continue;
            p.lines.push_back(net_.lines[li].id);
            if (p.line.empty()) {
                p.line = net_.lines[li].id;
                p.mode = net_.lines[li].mode;
            }
        }
    return p;
}

std::vector<SearchHit> DemoRouteProvider::search(const std::string& query, std::size_t limit) const {
    std::vector<SearchHit> out;
    if (!ready_) return out;
    for (const rotaist::SearchHit& h : search_.search(query, limit))
        out.push_back(SearchHit{h.stop, h.score, h.kind});
    return out;
}

RouteResult DemoRouteProvider::convert(const Route& r) const {
    RouteResult out;
    out.profile = Profile::Demo;
    out.found = r.status == RouteStatus::Ok;
    if (!out.found) {
        out.error = !r.message.empty() ? r.message : std::string(status_name(r.status));
        return out;
    }

    out.ride_segments = r.hops;
    out.transfers = r.transfers;
    // Demo ağında aktarma aynı durakta yapılır; her sürüş segmenti yeni durak.
    out.service_point_visits = r.hops + 1;
    out.unique_named_stations = r.stop_count;
    out.time_known = true;
    out.time_note = "Demo ağı temsilî süreleri; resmî tarife değildir.";

    // Şematik overlay: ardışık aynı durakları tekilleştir.
    std::vector<int> path_stops;
    int prev = -1;
    for (int s : r.state_path) {
        int stop = net_.states[s].stop;
        if (stop != prev) {
            path_stops.push_back(stop);
            prev = stop;
        }
    }
    auto point_of = [&](int stop) {
        return MapPoint{net_.stops[stop].x, net_.stops[stop].y};
    };
    for (int stop : path_stops) out.overlay.route.push_back(point_of(stop));
    if (!path_stops.empty()) {
        out.overlay.has_start = true;
        out.overlay.has_end = true;
        out.overlay.start = point_of(path_stops.front());
        out.overlay.end = point_of(path_stops.back());
    }
    out.overlay.geographic = false;

    for (const Leg& leg : r.legs) {
        RouteLeg item;
        item.transfer = leg.is_transfer;
        item.from = leg.from_stop;
        item.to = leg.to_stop;
        item.from_name = leg.from_stop >= 0 ? net_.stops[leg.from_stop].name : "";
        item.to_name = leg.to_stop >= 0 ? net_.stops[leg.to_stop].name : "";

        OverlayLeg oleg;
        oleg.transfer = leg.is_transfer;
        oleg.has_from_to = leg.from_stop >= 0 && leg.to_stop >= 0;
        if (oleg.has_from_to) {
            oleg.from = point_of(leg.from_stop);
            oleg.to = point_of(leg.to_stop);
        }

        if (leg.is_transfer) {
            item.time_known = true;
            item.time_min = leg.walk_min;
            item.geometry = LegGeometry::None;
            item.walk_verification = "demo ağı varsayımı";
            item.note = "Aktarma yürüyüşü (demo ağı varsayımı)";
            if (leg.from_stop >= 0) out.overlay.transfers.push_back(point_of(leg.from_stop));
        } else if (leg.line >= 0) {
            const Line& ln = net_.lines[leg.line];
            item.line = ln.id;
            item.mode = ln.mode;
            item.ride_segments = leg.hops;
            item.time_known = true;
            item.time_min = leg.ride_min + leg.wait_min;
            item.note = leg.wait_min > 0.01
                            ? "Sürüş + bekleme (temsilî)"
                            : "Sürüş süresi (temsilî)";
            const std::vector<int> indices = leg_stop_indices(net_, leg);
            item.stops = names_of(net_, indices);
            item.geometry = LegGeometry::Schematic;
            oleg.line = ln.id;
            oleg.mode = ln.mode;
            oleg.geometry = LegGeometry::Schematic;
            for (int stop : indices) oleg.points.push_back(point_of(stop));
        }
        out.legs.push_back(std::move(item));
        out.overlay.legs.push_back(std::move(oleg));
    }
    return out;
}

std::vector<RouteResult> DemoRouteProvider::routes(int from, int to,
                                                   const RouteOptions& options) const {
    std::vector<RouteResult> out;
    if (!ready_) {
        RouteResult r;
        r.profile = Profile::Demo;
        r.error = error_;
        out.push_back(std::move(r));
        return out;
    }
    const ds::DynamicArray<Route> routes =
        planner_.with_alternatives(from, to, options.mode, options.depart, options.alternatives);
    for (const Route& r : routes) out.push_back(convert(r));
    if (out.empty()) {
        RouteResult r;
        r.profile = Profile::Demo;
        r.error = "Demo ağında rota üretilemedi.";
        out.push_back(std::move(r));
    }
    return out;
}

} // namespace rotaist::app
