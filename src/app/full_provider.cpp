#include "full_provider.hpp"

#include <algorithm>
#include <cmath>
#include <cstdio>
#include <limits>
#include <string>
#include <vector>

namespace rotaist::app {
namespace {

MapPoint point_of(const transit::Stop& s) {
    return MapPoint{s.point.lat, s.point.lon};
}

void append_unique(std::vector<MapPoint>& out, const MapPoint& p) {
    if (out.empty() || out.back().x != p.x || out.back().y != p.y) out.push_back(p);
}

double dist2(const geo::GeoPoint& a, const geo::GeoPoint& b) {
    const double dy = a.lat - b.lat;
    const double dx = a.lon - b.lon;
    return dx * dx + dy * dy;
}

std::size_t nearest_shape_point(const std::vector<geo::GeoPoint>& shape,
                                const geo::GeoPoint& target, std::size_t start) {
    std::size_t best = start;
    double best_d = std::numeric_limits<double>::max();
    for (std::size_t i = start; i < shape.size(); ++i) {
        const double d = dist2(shape[i], target);
        if (d < best_d) { best_d = d; best = i; }
    }
    return best;
}

std::vector<MapPoint> stop_polyline(const transit::Network& net,
                                    const transit::RouteLegPlan& leg) {
    std::vector<MapPoint> out;
    if (!leg.stops.empty()) {
        for (int si : leg.stops) {
            if (si >= 0 && si < static_cast<int>(net.stops.size()))
                append_unique(out, point_of(net.stops[si]));
        }
    } else {
        if (leg.from_stop >= 0 && leg.from_stop < static_cast<int>(net.stops.size()))
            append_unique(out, point_of(net.stops[leg.from_stop]));
        if (leg.to_stop >= 0 && leg.to_stop < static_cast<int>(net.stops.size()))
            append_unique(out, point_of(net.stops[leg.to_stop]));
    }
    return out;
}

std::vector<MapPoint> ride_points(const transit::Network& net,
                                  const transit::RouteLegPlan& leg,
                                  bool& exact_road_geometry) {
    exact_road_geometry = false;
    std::vector<MapPoint> out;
    if (leg.pattern < 0 || leg.pattern >= static_cast<int>(net.patterns.size()))
        return stop_polyline(net, leg);
    const transit::Pattern& p = net.patterns[leg.pattern];
    if (p.shape.empty()) return stop_polyline(net, leg);

    const bool stop_shape = p.shape_kind.find("stop_polyline") != std::string::npos;
    if (stop_shape && p.shape.size() == p.stops.size() &&
        leg.from_index >= 0 && leg.to_index >= leg.from_index &&
        leg.to_index < static_cast<int>(p.shape.size())) {
        for (int i = leg.from_index; i <= leg.to_index; ++i)
            append_unique(out, MapPoint{p.shape[i].lat, p.shape[i].lon});
        return out;
    }

    // Resmî hat geometrisi: binilen ve inilen durağa en yakın geometri
    // noktaları arasını al. Bu, durak noktalarını birleştiren düz bir çizgi
    // değildir; kaynaklı yol/ray geometrisidir.
    if (leg.from_stop >= 0 && leg.from_stop < static_cast<int>(net.stops.size()) &&
        leg.to_stop >= 0 && leg.to_stop < static_cast<int>(net.stops.size())) {
        const geo::GeoPoint& a = net.stops[leg.from_stop].point;
        const geo::GeoPoint& b = net.stops[leg.to_stop].point;
        std::size_t i0 = nearest_shape_point(p.shape, a, 0);
        std::size_t i1 = nearest_shape_point(p.shape, b, 0);
        if (i0 <= i1) {
            for (std::size_t i = i0; i <= i1; ++i)
                append_unique(out, MapPoint{p.shape[i].lat, p.shape[i].lon});
        } else {
            for (std::size_t i = i0 + 1; i-- > i1;) {
                append_unique(out, MapPoint{p.shape[i].lat, p.shape[i].lon});
                if (i == 0) break;
            }
        }
        exact_road_geometry = !out.empty();
        if (!out.empty()) return out;
    }
    return stop_polyline(net, leg);
}

LegGeometry map_geometry(transit::GeometryQuality g) {
    switch (g) {
        case transit::GeometryQuality::Official: return LegGeometry::Official;
        case transit::GeometryQuality::Gtfs2024: return LegGeometry::Gtfs2024;
        case transit::GeometryQuality::StopPolyline: return LegGeometry::StopPolyline;
        case transit::GeometryQuality::Schematic: return LegGeometry::Schematic;
        default: return LegGeometry::None;
    }
}

// Kıta ayrımı yalnız yürüme adaylarını elemek için kullanılan coğrafi bir
// güvenlik kontrolüdür (İstanbul ilçeleri). Ulaşım verisi değildir; hiçbir
// durak/hat kaydı bu listeye göre birleştirilmez.
int continent_side(const std::string& d) {
    static const char* europe[] = {
        "Arnavutköy", "Avcılar", "Bağcılar", "Bahçelievler", "Bakırköy",
        "Başakşehir", "Bayrampaşa", "Beşiktaş", "Beylikdüzü", "Beyoğlu",
        "Büyükçekmece", "Çatalca", "Esenler", "Esenyurt", "Eyüpsultan",
        "Fatih", "Gaziosmanpaşa", "Güngören", "Kâğıthane", "Kağıthane",
        "Küçükçekmece", "Sarıyer", "Silivri", "Şişli", "Zeytinburnu"};
    static const char* asia[] = {
        "Adalar", "Ataşehir", "Beykoz", "Çekmeköy", "Kadıköy", "Kartal",
        "Maltepe", "Pendik", "Sancaktepe", "Sultanbeyli", "Şile", "Tuzla",
        "Ümraniye", "Üsküdar"};
    for (const char* n : europe) if (d == n) return 1;
    for (const char* n : asia) if (d == n) return 2;
    return 0;
}

std::string fmt_hhmm(int minutes) {
    int m = minutes % 1440;
    if (m < 0) m += 1440;
    char buf[8];
    std::snprintf(buf, sizeof(buf), "%02d:%02d", m / 60, m % 60);
    return std::string(buf);
}

} // namespace

FullRouteProvider::FullRouteProvider(const transit::Network& net, std::string load_error,
                                     const places::PlaceIndex* places)
    : net_(net), places_(places), ready_(net.ready()), error_(std::move(load_error)) {
    if (!ready_ && error_.empty())
        error_ = "Tam ağ verisi yüklenemedi (data/network/network.json).";
    int official_tr = 0, curated_tr = 0, unknown_tr = 0;
    for (const auto& t : net_.transfers) {
        if (t.confidence == transit::TransferConfidence::OfficialDataset) ++official_tr;
        else if (t.confidence == transit::TransferConfidence::CuratedMapping) ++curated_tr;
        else ++unknown_tr;
    }
    scope_ = std::to_string(net_.lines.size()) + " hat · " +
             std::to_string(net_.stops.size()) + " durak · " +
             std::to_string(net_.patterns.size()) + " desen · " +
             std::to_string(official_tr + curated_tr + unknown_tr) + " aktarma";
    data_note_ =
        "Lisanslar: İBB Açık Veri Lisansı (CC BY 4.0 uyumlu) — İETT GTFS/durak, Metro İstanbul "
        "GetStations, raylı aktarma listesi, İBB 2024 GTFS · ODbL — © OpenStreetMap contributors "
        "(harita döşemeleri ve OSM koordinatları) · Küratörlü M11/T2/T6 — Wikipedia/OSM sayfa "
        "lisansları; ayrıca bağımsız teyit edilmedi · curated_bus_rail — lisans ve URL manifestte "
        "tanımsız (UNKNOWN). Güncellik: İETT GTFS 2026 resmî portal son güncelleme 21.04.2026; "
        "07.12.2026 itibarıyla yaklaşık 7,5 ay eski. Geçerlilik penceresi 2026-03-16–2026-12-31 "
        "anlık görüntüyü kapsıyor; bu hizmetin aktif olduğunu kanıtlamaz. İBB 2024 GTFS: "
        "\"güncellenmeyecek\" "
        "(Marmaray/vapur/F2/F3 — tarihî veri). Kaynak/tarih/checksum: data/network/manifest.json";

    // Veri kalitesi özeti: kayıtların gerçek sınıfları (JSON'daki "verified"
    // alanına güvenilmez). Durak sınıfları "hizmette/hizmet dışı" değil,
    // servis desenine bağlılık olarak yazılır.
    int linked = 0, unlinked = 0;
    for (const auto& s : net_.stops)
        (s.service_status == transit::ServiceStatus::InServicePattern ? linked : unlinked)++;
    int g_official = 0, g_gtfs = 0, g_poly = 0, g_schematic = 0, g_none = 0;
    int t_official = 0, t_stale = 0, t_est = 0, t_notrips = 0, t_unknown = 0;
    int f_current = 0, f_stale = 0, f_future = 0, f_unknown = 0;
    for (const auto& l : net_.lines) {
        switch (l.freshness) {
            case transit::FreshnessStatus::CurrentWindow: ++f_current; break;
            case transit::FreshnessStatus::Stale: ++f_stale; break;
            case transit::FreshnessStatus::Future: ++f_future; break;
            default: ++f_unknown; break;
        }
    }
    for (const auto& p : net_.patterns) {
        switch (p.geometry_quality) {
            case transit::GeometryQuality::Official: ++g_official; break;
            case transit::GeometryQuality::Gtfs2024: ++g_gtfs; break;
            case transit::GeometryQuality::StopPolyline: ++g_poly; break;
            case transit::GeometryQuality::Schematic: ++g_schematic; break;
            default: ++g_none; break;
        }
        switch (p.time_quality) {
            case transit::TimeQuality::Official: ++t_official; break;
            case transit::TimeQuality::Gtfs2024Stale: ++t_stale; break;
            case transit::TimeQuality::Estimated: ++t_est; break;
            case transit::TimeQuality::NoTrips: ++t_notrips; break;
            default: ++t_unknown; break;
        }
    }
    quality_note_ =
        "Veri kalitesi · Durak: " + std::to_string(linked) +
        " servis desenine bağlı, " + std::to_string(unlinked) +
        " servis deseni yok (hizmet aktifliği doğrulanmadı; rotalanamaz) · Geçerlilik: " +
        std::to_string(f_current) + " pencere içinde, " + std::to_string(f_stale) +
        " eski, " + std::to_string(f_future) + " gelecekte, " +
        std::to_string(f_unknown) + " bilinmiyor · Geometri: " +
        std::to_string(g_official) + " kaynaklı, " + std::to_string(g_gtfs) +
        " GTFS-2024, " + std::to_string(g_poly) + " durak noktası, " +
        std::to_string(g_schematic) + " şematik, " + std::to_string(g_none) +
        " yok · Süre: " + std::to_string(t_official) + " kaynaklı, " +
        std::to_string(t_stale) + " 2024 (eski), " + std::to_string(t_est) +
        " tahmini, " +         std::to_string(t_notrips) + " sefersiz, " +
        std::to_string(t_unknown) + " bilinmiyor · Aktarma: " +
        std::to_string(official_tr) + " resmî veri seti kaydı (bağımsız doğrulanmadı), " +
        std::to_string(curated_tr) +
        " küratörlü (bağımsız doğrulanmadı), " + std::to_string(unknown_tr) +
        " kaynağı belirsiz · " + std::to_string(net_.duplicate_stop_sequence_groups()) +
        " aynı-durak-dizisi desen grubu (silinmedi) · İlçe: kaynakta yok";

    // Tarih/saat desteğinin gerçek sınırları: takvim var/yok, tarihî tarife ve
    // sefersiz desenler ayrı ayrı sayılır. Eksik takvim gizlenmez.
    int cal_known = 0, cal_unknown = 0, stale = 0, no_trips = 0, calendar_dates = 0;
    for (const auto& p : net_.patterns) {
        if (p.service_info_known) ++cal_known; else ++cal_unknown;
        if (p.time_quality == transit::TimeQuality::Gtfs2024Stale) ++stale;
        if (p.time_quality == transit::TimeQuality::NoTrips) ++no_trips;
        if (!p.service_ids.empty()) ++calendar_dates;
    }
    schedule_note_ =
        "Tarih/saat · manifest service_calendar " +
        std::string(net_.service_calendar_available ? "yüklendi" : "YOK") + "; " +
        std::to_string(cal_known) + " desen takvimli, " + std::to_string(cal_unknown) +
        " takvimsiz. Takvimsiz desen seçilen gün çalışıyor sayılmaz; gün seçilmezse "
        "statik/ortalama sonuç üretilir. calendar_dates.txt (resmî tatil/istisna günleri) "
        "veri paketinde YOK; yalnız haftalık service_calendar uygulanır. " +
        std::to_string(stale) + " desen 2024 GTFS tarifeli (tarihî; 2026 gününde kullanılmaz), " +
        std::to_string(no_trips) + " desen sefersiz (süre tahmini). " +
        std::to_string(calendar_dates) + " desende GTFS service_id var.";
}

PlaceInfo FullRouteProvider::place(int index) const {
    PlaceInfo p;
    if (index < 0 || index >= static_cast<int>(net_.stops.size())) return p;
    const transit::Stop& s = net_.stops[index];
    p.index = index;
    p.id = s.id;
    p.name = s.name;
    p.district = s.district;
    p.has_geo = true;
    p.routable = net_.stop_routable(index);
    p.geo = s.point;
    const auto lines = net_.lines_at_stop(index);
    p.lines.reserve(lines.size());
    for (int li : lines) {
        if (li >= 0 && li < static_cast<int>(net_.lines.size()))
            p.lines.push_back(net_.lines[li].code);
    }
    if (!p.lines.empty()) {
        p.line = p.lines.front();
        for (int li : lines) {
            if (li >= 0 && li < static_cast<int>(net_.lines.size())) {
                p.mode = net_.lines[li].mode;
                break;
            }
        }
    } else {
        p.line = s.code;
        if (!s.modes.empty()) p.mode = s.modes.front();
    }
    return p;
}

std::vector<SearchHit> FullRouteProvider::search(const std::string& query,
                                                 std::size_t limit) const {
    std::vector<SearchHit> out;
    if (!ready_) return out;
    for (const auto& h : net_.search(query, limit))
        out.push_back(SearchHit{h.stop, h.score, h.kind, h.routable});
    return out;
}

RouteResult FullRouteProvider::convert(const transit::RoutePlan& plan,
                                       const RouteOptions& options) const {
    RouteResult out;
    out.profile = Profile::Full;
    out.found = plan.found;
    if (!plan.found) {
        out.error = plan.error.empty() ? "Rota bulunamadı." : plan.error;
        return out;
    }

    out.transfers = plan.transfers;
    out.ride_segments = plan.ride_segments;
    out.service_point_visits = plan.service_point_visits;
    out.unique_named_stations = plan.unique_named_stations;
    out.time_known = plan.time_known;
    out.time_estimated = plan.time_estimated;
    out.time_note = plan.note;
    {
        std::string prefix;
        if (!options.service_date.empty())
            prefix += options.service_date + " servis günü. ";
        if (options.depart >= 0)
            prefix += "Kalkış " + fmt_hhmm(options.depart) + ". ";
        else if (options.mode == QueryMode::Fast)
            prefix += "Statik süre; ortalama bekleme (sıklık/2, tahmini) dahil, "
                      "tarife saati değil. ";
        if (options.mode != QueryMode::Fast)
            prefix += std::string("Öncelik: ") + mode_name(options.mode) + ". ";
        out.time_note = prefix + out.time_note;
    }
    // Hangi bacakların gerçekten zaman bakımından değerlendirildiği sayılır;
    // tahminî ile tarife karıştırılmaz.
    int known_legs = 0, est_legs = 0;
    for (const auto& l : plan.legs) {
        if (l.time_known) ++known_legs;
        if (l.time_estimated) ++est_legs;
    }
    out.time_note += " " + std::to_string(known_legs) + "/" +
                     std::to_string(plan.legs.size()) + " bacak süresi biliniyor";
    if (est_legs > 0) out.time_note += ", " + std::to_string(est_legs) + " tahmini";
    out.time_note += ".";
    if (!options.service_date.empty())
        out.time_note += " calendar_dates.txt yok: resmî tatil/istisna günleri uygulanmadı.";

    out.overlay.geographic = true;
    out.overlay.has_start = plan.legs.empty() ? false : true;
    out.overlay.has_end = plan.legs.empty() ? false : true;

    for (const auto& leg : plan.legs) {
        RouteLeg item;
        item.transfer = leg.transfer;
        item.walk = leg.walk;
        item.from = leg.from_stop;
        item.to = leg.to_stop;
        item.ride_segments = leg.ride_segments;
        item.time_known = leg.time_known;
        item.time_estimated = leg.time_estimated;
        item.note = leg.note;
        item.time_min = static_cast<double>(leg.wait_sec + leg.travel_sec) / 60.0;

        if (leg.from_stop >= 0 && leg.from_stop < static_cast<int>(net_.stops.size()))
            item.from_name = net_.stops[leg.from_stop].name;
        if (leg.to_stop >= 0 && leg.to_stop < static_cast<int>(net_.stops.size()))
            item.to_name = net_.stops[leg.to_stop].name;
        // Konum uçları ve sağlayıcı etiketleri durak adının yerine geçer.
        if (!leg.from_name.empty()) item.from_name = leg.from_name;
        if (!leg.to_name.empty()) item.to_name = leg.to_name;
        item.from_is_point = leg.from_is_point;
        item.to_is_point = leg.to_is_point;

        OverlayLeg oleg;
        oleg.transfer = leg.transfer;
        oleg.walk = leg.walk;
        oleg.has_from_to = leg.from_stop >= 0 && leg.to_stop >= 0;

        // Aktarma/yürüme: yalnız veride kayıtlı mesafe ve kaynak; konum
        // ucundaki yürüme düz çizgi tahminidir ve öyle etiketlenir.
        if (leg.transfer || leg.walk) {
            item.geometry = LegGeometry::None;
            if (leg.from_stop >= 0 && leg.to_stop >= 0) {
                const transit::Transfer* tr = nullptr;
                for (const auto& cand : net_.transfers) {
                    if (cand.from == leg.from_stop && cand.to == leg.to_stop) { tr = &cand; break; }
                }
                if (tr) {
                    item.walk_m = tr->walk_m;
                    item.walk_distance_known = true;
                    item.walk_source = tr->source_id;
                    item.walk_verification = transit::transfer_verification_label(tr->verification);
                    item.note += " Kayıtlı mesafe " + std::to_string(tr->walk_m) +
                                 " m (" + std::string(transit::transfer_source_type_label(tr->source_type)) +
                                 "); süre düz mesafeden tahminî, gerçek yaya rotası değil.";
                } else {
                    item.note += " Kayıtlı aktarma mesafesi bulunamadı; yürüme süresi tahminî.";
                }
            } else {
                item.walk_m = leg.walk_m;
                item.walk_distance_known = false;
                item.walk_source = "straight_line_estimate";
                item.walk_verification = "bağımsız doğrulanmadı";
                item.note += " Yürüme mesafesi düz çizgi × 1,30 tahminidir; "
                             "gerçek yaya yolu ve erişim doğrulanmadı.";
            }
        }
        if (leg.from_stop >= 0 && leg.from_stop < static_cast<int>(net_.stops.size()))
            oleg.from = point_of(net_.stops[leg.from_stop]);
        if (leg.to_stop >= 0 && leg.to_stop < static_cast<int>(net_.stops.size()))
            oleg.to = point_of(net_.stops[leg.to_stop]);
        if (leg.from_is_point && plan.has_start_point) {
            oleg.from = MapPoint{plan.start_point.lat, plan.start_point.lon};
            oleg.has_from_to = true;
        }
        if (leg.to_is_point && plan.has_end_point) {
            oleg.to = MapPoint{plan.end_point.lat, plan.end_point.lon};
            oleg.has_from_to = true;
        }

        if (leg.walk) {
            item.time_min = static_cast<double>(leg.travel_sec) / 60.0;
            if (oleg.has_from_to) {
                append_unique(oleg.points, oleg.from);
                append_unique(oleg.points, oleg.to);
                append_unique(out.overlay.route, oleg.from);
                append_unique(out.overlay.route, oleg.to);
                if (leg.from_stop >= 0 && leg.to_stop >= 0)
                    append_unique(out.overlay.transfers, oleg.from);
            }
        } else if (leg.ride_segments > 0) {
            if (leg.line >= 0 && leg.line < static_cast<int>(net_.lines.size())) {
                const transit::Line& ln = net_.lines[leg.line];
                item.line = ln.code;
                item.mode = ln.mode;
                item.color = ln.color;
                oleg.line = ln.code;
                oleg.mode = ln.mode;
                oleg.color = ln.color;
            }
            for (int si : leg.stops) {
                if (si >= 0 && si < static_cast<int>(net_.stops.size())) {
                    const geo::GeoPoint& sp = net_.stops[si].point;
                    item.stops.push_back(net_.stops[si].name);
                    append_unique(oleg.stop_points, MapPoint{sp.lat, sp.lon});
                }
            }
            bool exact = false;
            oleg.points = ride_points(net_, leg, exact);
            if (leg.pattern >= 0 && leg.pattern < static_cast<int>(net_.patterns.size())) {
                const transit::Pattern& p = net_.patterns[leg.pattern];
                // Geometri ve süre kalitesi olduğu gibi yazılır; stop_polyline
                // "gerçek ray geometrisi" diye sunulmaz.
                item.geometry = map_geometry(p.geometry_quality);
                if (!exact && p.geometry_quality == transit::GeometryQuality::Official)
                    item.geometry = LegGeometry::StopPolyline;
                item.note += std::string(" Geometri: ") +
                             transit::geometry_quality_label(p.geometry_quality) + ".";
                if (!exact && p.geometry_quality == transit::GeometryQuality::Official)
                    item.note += " Bu bacak için resmî geometri dilimi bulunamadı, durak noktaları kullanıldı.";
                if (p.time_quality == transit::TimeQuality::Gtfs2024Stale)
                    item.note += " Süre 2024 GTFS kaynaklı, güncel olmayabilir.";
                else if (p.time_quality == transit::TimeQuality::NoTrips)
                    item.note += " Sefer sayısı bilinmiyor; süre kaynaklı toplam süreden oranlandı.";
            }
            oleg.geometry = item.geometry;
            for (const auto& p : oleg.points) append_unique(out.overlay.route, p);
            if (oleg.has_from_to) {
                append_unique(out.overlay.route, oleg.from);
                append_unique(out.overlay.route, oleg.to);
            }
        } else if (leg.transfer) {
            if (oleg.has_from_to) {
                append_unique(out.overlay.transfers, oleg.from);
                append_unique(out.overlay.transfers, oleg.to);
                append_unique(out.overlay.route, oleg.from);
            }
        }

        out.legs.push_back(std::move(item));
        out.overlay.legs.push_back(std::move(oleg));
    }

    if (!plan.legs.empty()) {
        const auto& first = plan.legs.front();
        const auto& last = plan.legs.back();
        if (plan.has_start_point) {
            out.overlay.start = MapPoint{plan.start_point.lat, plan.start_point.lon};
            out.overlay.has_start = true;
            out.start_is_point = true;
        } else if (first.from_stop >= 0 && first.from_stop < static_cast<int>(net_.stops.size())) {
            out.overlay.start = point_of(net_.stops[first.from_stop]);
        }
        if (plan.has_end_point) {
            out.overlay.end = MapPoint{plan.end_point.lat, plan.end_point.lon};
            out.overlay.has_end = true;
            out.end_is_point = true;
        } else if (last.to_stop >= 0 && last.to_stop < static_cast<int>(net_.stops.size())) {
            out.overlay.end = point_of(net_.stops[last.to_stop]);
        }
        out.access_walk_m = plan.access_walk_m;
        out.egress_walk_m = plan.egress_walk_m;
        out.start_label = plan.has_start_point ? "Başlangıç konumu"
                                              : (first.from_name.empty() ? out.start_label : first.from_name);
        out.end_label = plan.has_end_point ? "Varış konumu"
                                          : (last.to_name.empty() ? out.end_label : last.to_name);
        append_unique(out.overlay.route, out.overlay.start);
        append_unique(out.overlay.route, out.overlay.end);
    }
    if (out.access_walk_m > 0 || out.egress_walk_m > 0) {
        out.time_note += " İlk yürüme " + std::to_string(out.access_walk_m) +
                         " m, son yürüme " + std::to_string(out.egress_walk_m) +
                         " m (düz çizgi tahmini, doğrulanmadı).";
    }
    return out;
}

std::vector<RouteResult> FullRouteProvider::routes(int from, int to,
                                                   const RouteOptions& options) const {
    std::vector<RouteResult> out;
    if (!ready_) {
        RouteResult r;
        r.profile = Profile::Full;
        r.error = error_;
        out.push_back(std::move(r));
        return out;
    }
    if (!supports_mode(options.mode)) {
        RouteResult r;
        r.profile = Profile::Full;
        if (options.mode == QueryMode::Accessible)
            r.error = "Erişilebilirlik verisi kaynaklarda yok; erişilebilir rota üretilmedi.";
        else
            r.error = "Tam ağ profilinde bu mod desteklenmiyor. "
                      "Hızlı, az aktarma, az yürüme veya az sürüş seçin.";
        out.push_back(std::move(r));
        return out;
    }

    transit::RouteQuery q;
    q.mode = options.mode;
    q.depart = options.depart;
    q.mode_mask = options.mode_mask;
    q.max_walk_m = options.max_walk_m;
    q.alternatives = options.alternatives;
    q.service_date = options.service_date;

    auto plans = net_.routes(from, to, q);
    if (plans.empty()) {
        RouteResult r;
        r.profile = Profile::Full;
        r.error = "Rota bulunamadı.";
        out.push_back(std::move(r));
        return out;
    }
    for (const auto& p : plans) out.push_back(convert(p, options));
    return out;
}

std::vector<RouteResult> FullRouteProvider::routes_endpoints(const RouteEndpoint& from,
                                                             const RouteEndpoint& to,
                                                             const RouteOptions& options) const {
    std::vector<RouteResult> out;
    auto fail = [&](const std::string& msg) {
        RouteResult r;
        r.profile = Profile::Full;
        r.error = msg;
        out.push_back(std::move(r));
        return out;
    };
    if (!ready_)
        return fail(error_.empty() ? "Tam ağ verisi yüklenemedi." : error_);
    if (!from.ready() || !to.ready())
        return fail("Başlangıç veya varış noktası seçilmedi.");
    if (from.is_stop() && to.is_stop()) return routes(from.place, to.place, options);
    if (!supports_mode(options.mode))
        return fail("Seçili rota modu Tüm İstanbul profilinde desteklenmiyor.");

    auto candidates = [&](const RouteEndpoint& e) {
        std::vector<std::pair<int, int>> v;
        if (e.is_stop()) {
            v.push_back({e.place, 0});
            return v;
        }
        v = net_.nearby_stops({e.lat, e.lon}, options.max_access_walk_m, 8);
        // Su geçişi koruması: iki uç bilinen ilçelerde ve farklı kıtalarda ise
        // düz çizgi yürüme adayı kabul edilmez. Bu bir yaya ağı değildir;
        // yalnız gerçek dışı deniz geçişini engeller.
        if (places_ && !e.district.empty()) {
            const int side = continent_side(e.district);
            if (side != 0) {
                v.erase(std::remove_if(v.begin(), v.end(), [&](const std::pair<int, int>& c) {
                            if (c.first < 0 || c.first >= static_cast<int>(net_.stops.size())) return true;
                            const std::string sd =
                                places_->stop_district(net_.stops[c.first].id);
                            const int cs = continent_side(sd);
                            return cs != 0 && cs != side;
                        }), v.end());
            }
        }
        if (v.size() > 6) v.resize(6);
        return v;
    };

    const auto starts = candidates(from);
    const auto goals = candidates(to);
    if (starts.empty())
        return fail("Başlangıç konumuna " + std::to_string(options.max_access_walk_m) +
                    " m içinde kullanılabilir durak bulunamadı.");
    if (goals.empty())
        return fail("Varış konumuna " + std::to_string(options.max_access_walk_m) +
                    " m içinde kullanılabilir durak bulunamadı.");

    transit::RouteQuery q;
    q.mode = options.mode;
    q.depart = options.depart;
    q.mode_mask = options.mode_mask;
    q.max_walk_m = options.max_walk_m;
    q.service_date = options.service_date;
    auto plans = net_.routes_from_candidates(starts, goals, q);
    if (plans.empty()) return fail("Konumdan konuma rota bulunamadı.");
    // Uç koordinatları plana yazılır: yürüme bacaklarının harita uçları
    // (0,0) yerine gerçek başlangıç/varış noktasını kullanır.
    for (auto& p : plans) {
        if (!p.found) continue;
        if (from.has_point) { p.has_start_point = true; p.start_point = {from.lat, from.lon}; }
        if (to.has_point) { p.has_end_point = true; p.end_point = {to.lat, to.lon}; }
    }
    for (const auto& p : plans) {
        RouteResult r = convert(p, options);
        if (r.found) {
            if (from.has_point) {
                r.start_is_point = true;
                r.start_label = from.label.empty() ? "Başlangıç konumu" : from.label;
                r.overlay.start = MapPoint{from.lat, from.lon};
                r.overlay.has_start = true;
                append_unique(r.overlay.route, r.overlay.start);
            }
            if (to.has_point) {
                r.end_is_point = true;
                r.end_label = to.label.empty() ? "Varış konumu" : to.label;
                r.overlay.end = MapPoint{to.lat, to.lon};
                r.overlay.has_end = true;
                append_unique(r.overlay.route, r.overlay.end);
            }
            if (!from.has_point && !from.label.empty()) r.start_label = from.label;
            if (!to.has_point && !to.label.empty()) r.end_label = to.label;
            // Yürüme bacaklarının uç adları kullanıcı etiketiyle değiştirilir.
            if (!r.legs.empty() && r.legs.front().walk && r.legs.front().from_is_point &&
                from.has_point && !from.label.empty())
                r.legs.front().from_name = from.label;
            if (!r.legs.empty() && r.legs.back().walk && r.legs.back().to_is_point &&
                to.has_point && !to.label.empty())
                r.legs.back().to_name = to.label;
        }
        out.push_back(std::move(r));
    }
    return out;
}

} // namespace rotaist::app
