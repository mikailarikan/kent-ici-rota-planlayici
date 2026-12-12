#include "network.hpp"
#include "nlohmann/json.hpp"

#include <algorithm>
#include <array>
#include <cmath>
#include <fstream>
#include <limits>
#include <queue>
#include <set>
#include <sstream>
#include <stdexcept>
#include <tuple>
#include <utility>

using nlohmann::json;

namespace rotaist::transit {
namespace {

constexpr int kInf = std::numeric_limits<int>::max() / 4;
constexpr int kUnknownTravelSec = 600;   // yalnız sıralama cezası; süre olarak sunulmaz
constexpr double kWalkMps = 1.2;
// Aktarma sırasında araç değiştirme (inme + platform + yeniden binme) için
// asgari süre. Kaynak veri setinde aktarma süresi alanı yoktur; bu değer
// "aynı durakta bile en az 2 dakika gerekir" varsayımıdır ve yalnız yeniden
// binişlerde (kind == 1) uygulanır. İlk binişte uygulanmaz.
constexpr int kMinTransferSec = 120;
// Sıklığı bilinmeyen bir hatta binişte bekleme 0 varsayılmaz. Bu değer
// yalnız SIRALAMA maliyetidir (10 dk); kullanıcıya süre olarak yazılmaz ve
// plan "bekleme bilinmiyor" olarak işaretlenir.
constexpr int kUnknownWaitSec = 600;

// Düz çizgi (haversine) mesafesi. Yaya bağlantısı için 1,30 kestirme
// çarpanıyla sokak mesafesi tahmini yapılır; bu değer GERÇEK yaya rotası
// değildir ve arayüzde tahmini olarak işaretlenir.
double earth_meters(double lat1, double lon1, double lat2, double lon2) {
    constexpr double kR = 6371000.0;
    const double p1 = lat1 * 3.14159265358979323846 / 180.0;
    const double p2 = lat2 * 3.14159265358979323846 / 180.0;
    const double dp = p2 - p1;
    const double dl = (lon2 - lon1) * 3.14159265358979323846 / 180.0;
    const double a = std::sin(dp / 2) * std::sin(dp / 2) +
                     std::cos(p1) * std::cos(p2) * std::sin(dl / 2) * std::sin(dl / 2);
    return 2.0 * kR * std::asin(std::min(1.0, std::sqrt(a)));
}

std::string jstr(const json& o, const char* key, const std::string& def = "") {
    auto it = o.find(key);
    if (it == o.end() || it->is_null()) return def;
    if (it->is_string()) return it->get<std::string>();
    return def;
}

int jint(const json& o, const char* key, int def = 0) {
    auto it = o.find(key);
    if (it == o.end() || it->is_null()) return def;
    if (it->is_number_integer()) return it->get<int>();
    if (it->is_number_unsigned()) return static_cast<int>(it->get<unsigned>());
    if (it->is_number_float()) return static_cast<int>(it->get<double>());
    return def;
}

std::map<std::string, int> jint_map(const json& o, const char* key) {
    std::map<std::string, int> out;
    auto it = o.find(key);
    if (it == o.end() || it->is_null() || !it->is_object()) return out;
    for (auto kv = it->begin(); kv != it->end(); ++kv) {
        if (kv.value().is_number_integer()) out[kv.key()] = kv.value().get<int>();
        else if (kv.value().is_number_unsigned())
            out[kv.key()] = static_cast<int>(kv.value().get<unsigned>());
    }
    return out;
}

double jdouble(const json& o, const char* key, double def = 0.0) {
    auto it = o.find(key);
    if (it == o.end() || it->is_null()) return def;
    if (it->is_number()) return it->get<double>();
    return def;
}

bool jbool(const json& o, const char* key, bool def = false) {
    auto it = o.find(key);
    if (it == o.end() || it->is_null()) return def;
    if (it->is_boolean()) return it->get<bool>();
    return def;
}

std::vector<int> jint_array(const json& o, const char* key) {
    std::vector<int> out;
    auto it = o.find(key);
    if (it == o.end() || it->is_null() || !it->is_array()) return out;
    out.reserve(it->size());
    for (const auto& v : *it) {
        if (v.is_number_integer()) out.push_back(v.get<int>());
        else if (v.is_number_unsigned()) out.push_back(static_cast<int>(v.get<unsigned>()));
        else if (v.is_number_float()) out.push_back(static_cast<int>(v.get<double>()));
        else out.push_back(-1);
    }
    return out;
}

std::vector<std::string> jstr_array(const json& o, const char* key) {
    std::vector<std::string> out;
    auto it = o.find(key);
    if (it == o.end() || it->is_null() || !it->is_array()) return out;
    out.reserve(it->size());
    for (const auto& v : *it) {
        if (v.is_string()) out.push_back(v.get<std::string>());
    }
    return out;
}

bool valid_geo(const geo::GeoPoint& p) {
    return std::isfinite(p.lat) && std::isfinite(p.lon) &&
           p.lat >= -90.0 && p.lat <= 90.0 && p.lon >= -180.0 && p.lon <= 180.0;
}

std::vector<geo::GeoPoint> parse_shape(const json& o) {
    std::vector<geo::GeoPoint> out;
    auto it = o.find("shape");
    if (it == o.end() || it->is_null() || !it->is_array()) return out;
    out.reserve(it->size());
    for (const auto& p : *it) {
        if (!p.is_array() || p.size() < 2) continue;
        geo::GeoPoint g{};
        if (p[0].is_number()) g.lat = p[0].get<double>();
        if (p[1].is_number()) g.lon = p[1].get<double>();
        if (valid_geo(g)) out.push_back(g);
    }
    return out;
}

// İmza desen indeksine değil, hattın gerçek durak dizisine dayanır. Aynı
// güzergâhı paylaşan sefer varyantları (ör. vapur desenleri) böylece ayrı
// "alternatif rota" gibi tekrar sunulmaz.
std::string signature_of(const RoutePlan& r) {
    std::string s;
    for (const auto& leg : r.legs) {
        if (leg.walk) {
            s += "W" + std::to_string(leg.from_stop) + "-" + std::to_string(leg.to_stop) + ";";
        } else if (leg.ride_segments > 0) {
            s += "R" + std::to_string(leg.line) + ":";
            for (int si : leg.stops) s += std::to_string(si) + ",";
            s += ";";
        }
    }
    return s;
}

struct Metric {
    int primary = 0;
    int time = 0;
    int transfers = 0;
    int walk = 0;
    int rides = 0;
};

Metric metric_of(const RoutePlan& r, QueryMode mode) {
    Metric m;
    m.time = r.time_sec;
    m.transfers = r.transfers;
    m.walk = r.walk_m;
    m.rides = r.ride_segments;
    switch (mode) {
        case QueryMode::FewestTransfers: m.primary = r.transfers; break;
        case QueryMode::FewestWalking:   m.primary = r.walk_m; break;
        case QueryMode::FewestRides:     m.primary = r.ride_segments; break;
        default:                         m.primary = r.time_sec; break;
    }
    return m;
}

bool metric_less(const Metric& a, const Metric& b, QueryMode mode) {
    if (a.primary != b.primary) return a.primary < b.primary;
    switch (mode) {
        case QueryMode::FewestTransfers:
            if (a.time != b.time) return a.time < b.time;
            if (a.walk != b.walk) return a.walk < b.walk;
            if (a.rides != b.rides) return a.rides < b.rides;
            break;
        case QueryMode::FewestWalking:
            if (a.time != b.time) return a.time < b.time;
            if (a.transfers != b.transfers) return a.transfers < b.transfers;
            if (a.rides != b.rides) return a.rides < b.rides;
            break;
        case QueryMode::FewestRides:
            if (a.time != b.time) return a.time < b.time;
            if (a.transfers != b.transfers) return a.transfers < b.transfers;
            if (a.walk != b.walk) return a.walk < b.walk;
            break;
        default:
            if (a.transfers != b.transfers) return a.transfers < b.transfers;
            if (a.walk != b.walk) return a.walk < b.walk;
            if (a.rides != b.rides) return a.rides < b.rides;
            break;
    }
    return false;
}

// ---------------------------------------------------------------- Sınıflar
// JSON'daki tek alanlardan veri kalitesi sınıfları türetilir. Hiçbir kayıt
// "doğrulandı" diye işaretlenmez; resmî olan yalnız kaynağı belgelenmiş olandır.
GeometryQuality geometry_quality_of(const std::string& kind) {
    if (kind == "official_route_geometry") return GeometryQuality::Official;
    if (kind == "gtfs_shape_2024") return GeometryQuality::Gtfs2024;
    if (kind == "stop_polyline") return GeometryQuality::StopPolyline;
    if (kind == "stop_polyline_schematic") return GeometryQuality::Schematic;
    return GeometryQuality::None;
}

TimeQuality pattern_time_quality(const Pattern& p, const Line& line) {
    if (p.trips == 0 && !p.time_known) return TimeQuality::NoTrips;
    // Tarife doğrudan 2024 GTFS'ten geldiyse hat tarihi 2026 olsa bile
    // sefer saatleri 2024 anlık görüntüsüdür; güncel tarife sayılmaz.
    if (p.time_basis.find("gtfs_2024") != std::string::npos)
        return TimeQuality::Gtfs2024Stale;
    // effective_date 2024 ile başlayan hat 2024 GTFS anlık görüntüsüdür;
    // bu veri seti İBB tarafından "güncellenmeyecek" olarak yayımlanmıştır.
    if (!line.effective_date.empty() && line.effective_date.rfind("2024", 0) == 0)
        return TimeQuality::Gtfs2024Stale;
    if (p.time_estimated || p.trips == 0) return TimeQuality::Estimated;
    if (p.time_known) return TimeQuality::Official;
    return TimeQuality::Unknown;
}

TransferSourceType transfer_source_type_of(const std::string& source_id) {
    if (source_id == "rail_transfers_xlsx") return TransferSourceType::OfficialDataset;
    if (source_id == "curated_bus_rail") return TransferSourceType::Curated;
    return TransferSourceType::Unknown;
}

TransferVerification transfer_verification_of(const std::string& source_id) {
    // Resmî veri setinde listelenmek, her çiftin bağımsız doğrulandığı anlamına
    // gelmez; bu yüzden ayrı bir "SourceListed" durumu kullanılır.
    if (source_id == "rail_transfers_xlsx") return TransferVerification::SourceListed;
    if (source_id == "curated_bus_rail") return TransferVerification::CuratedUnverified;
    return TransferVerification::Unknown;
}

TransferConfidence transfer_confidence_of(const std::string& source_id) {
    if (source_id == "rail_transfers_xlsx") return TransferConfidence::OfficialDataset;
    if (source_id == "curated_bus_rail") return TransferConfidence::CuratedMapping;
    return TransferConfidence::Unknown;
}

// effective_date "YYYY-MM-DD" veya "YYYY-MM-DD/YYYY-MM-DD" olabilir. Yalnız
// yıl içeren belirsiz değerler kanıt sayılmaz (Unknown döner).
// "YYYYMMDD" (GTFS) → "YYYY-MM-DD"; başka biçimde olduğu gibi döner.
std::string iso_from_gtfs8(const std::string& s) {
    if (s.size() != 8) return s;
    for (char c : s)
        if (c < '0' || c > '9') return s;
    return s.substr(0, 4) + "-" + s.substr(4, 2) + "-" + s.substr(6, 2);
}

int iso_date_key(const std::string& s) {
    if (s.size() < 10) return -1;
    int v = 0;
    for (int i = 0; i < 10; ++i) {
        if (i == 4 || i == 7) {
            if (s[i] != '-') return -1;
            continue;
        }
        if (s[i] < '0' || s[i] > '9') return -1;
        v = v * 10 + (s[i] - '0');
    }
    return v;
}

FreshnessStatus freshness_of(const std::string& effective_date,
                             const std::string& snapshot_at,
                             const std::string& source_id) {
    // İBB bu anlık görüntüyü "güncellenmeyecek" olarak yayımladı: tarih
    // aralığı ne olursa olsun tarihî veri olarak sınıflandırılır.
    if (source_id == "public_transport_gtfs_2024") return FreshnessStatus::Stale;
    const int ref = iso_date_key(snapshot_at);
    if (ref < 0 || effective_date.size() < 10) return FreshnessStatus::Unknown;
    const int start = iso_date_key(effective_date);
    if (start < 0) return FreshnessStatus::Unknown;
    // Tek tarih "bu tarihten itibaren geçerli" demektir; bitiş tarihi diye
    // yorumlanmaz. Yalnız aralık verildiğinde bitiş tarihi okunur.
    const std::size_t slash = effective_date.find('/', 10);
    const int end = slash == std::string::npos
                        ? 99999999
                        : iso_date_key(effective_date.substr(slash + 1));
    if (end < 0) return FreshnessStatus::Unknown;
    if (ref < start) return FreshnessStatus::Future;
    if (ref > end) return FreshnessStatus::Stale;
    return FreshnessStatus::CurrentWindow;
}

} // namespace

// Dışa açık salt-okunur sınıflandırıcılar (test/raporlama).
TransferSourceType classify_transfer_source(const std::string& source_id) {
    return transfer_source_type_of(source_id);
}
TransferVerification classify_transfer_verification(const std::string& source_id) {
    return transfer_verification_of(source_id);
}
TransferConfidence classify_transfer_confidence(const std::string& source_id) {
    return transfer_confidence_of(source_id);
}
FreshnessStatus classify_freshness(const std::string& effective_date,
                                   const std::string& snapshot_at,
                                   const std::string& source_id) {
    return freshness_of(effective_date, snapshot_at, source_id);
}

int weekday_of_date(const std::string& s) {
    if (s.size() != 10 || s[4] != '-' || s[7] != '-') return -1;
    static const int digits[8] = {0, 1, 2, 3, 5, 6, 8, 9};
    for (int i : digits)
        if (s[i] < '0' || s[i] > '9') return -1;
    const int y = (s[0] - '0') * 1000 + (s[1] - '0') * 100 + (s[2] - '0') * 10 + (s[3] - '0');
    const int m = (s[5] - '0') * 10 + (s[6] - '0');
    const int d = (s[8] - '0') * 10 + (s[9] - '0');
    if (m < 1 || m > 12 || d < 1 || d > 31) return -1;
    // Sakamoto: 0 = Pazar; 0 = Pazartesi olacak şekilde kaydırılır.
    static const int t[] = {0, 3, 2, 5, 0, 3, 5, 1, 4, 6, 2, 4};
    int yy = y;
    if (m < 3) --yy;
    int w = (yy + yy / 4 - yy / 100 + yy / 400 + t[m - 1] + d) % 7;
    if (w < 0) w += 7;
    return (w + 6) % 7;
}

// service_calendar yalnız manifest.json'da tutulur (network.json'da gün
// bilgisi yoktur). Aynı klasördeki manifest okunur; yoksa tarihli rota
// üretilmez, "bilinmeyen gün aktif sayılmaz" kuralı uygulanır.
bool Network::load_service_calendar(const std::string& network_path) {
    std::string dir = network_path;
    const std::size_t slash = dir.find_last_of("/\\");
    dir = slash == std::string::npos ? std::string() : dir.substr(0, slash + 1);
    std::ifstream f(dir + "manifest.json", std::ios::binary);
    if (!f) return false;
    try {
        json j;
        f >> j;
        auto sc = j.find("service_calendar");
        if (sc == j.end() || !sc->is_object()) return false;
        for (auto it = sc->begin(); it != sc->end(); ++it) {
            const json& o = it.value();
            CalendarSpec c;
            c.name = jstr(o, "name");
            c.start = iso_from_gtfs8(jstr(o, "start"));
            c.end = iso_from_gtfs8(jstr(o, "end"));
            c.active_on_reference = jbool(o, "active_on_reference_date", false);
            auto wd = o.find("weekdays");
            if (wd != o.end() && wd->is_array()) {
                for (std::size_t i = 0; i < 7 && i < wd->size(); ++i) {
                    const json& v = (*wd)[i];
                    if (v.is_string()) c.days[i] = v.get<std::string>() == "1";
                    else if (v.is_boolean()) c.days[i] = v.get<bool>();
                    else if (v.is_number_integer()) c.days[i] = v.get<int>() != 0;
                }
            }
            service_calendar_[it.key()] = c;
        }
    } catch (const std::exception&) {
        service_calendar_.clear();
        return false;
    }
    return !service_calendar_.empty();
}

// ============================================================================
// Yükleme
// ============================================================================
Network Network::load(const std::string& path, std::string* error) {
    try {
        std::ifstream f(path, std::ios::binary);
        if (!f) throw std::runtime_error("Tam ağ dosyası açılamadı: " + path);
        json j;
        f >> j;

        Network n;
        n.schema = jstr(j, "schema");
        if (n.schema.rfind("rotaist.transit.network", 0) != 0)
            throw std::runtime_error("Beklenmeyen ağ şeması: " + n.schema);
        n.generated_at = jstr(j, "generated_at");
        n.attribution = jstr(j, "attribution");
        n.license = jstr(j, "license",
                         "İBB Açık Veri Lisansı · Metro İstanbul · İETT · TCDD · "
                         "Şehir Hatları · © OpenStreetMap contributors (ODbL)");
        n.limitations = jstr_array(j, "limitations");

        // Hatlar
        auto lines_it = j.find("lines");
        if (lines_it == j.end() || !lines_it->is_array())
            throw std::runtime_error("Ağ dosyasında lines dizisi yok.");
        n.lines.reserve(lines_it->size());
        for (const auto& o : *lines_it) {
            Line l;
            l.id = jstr(o, "id");
            l.code = jstr(o, "code");
            l.name = jstr(o, "name");
            l.mode = jstr(o, "mode", "unknown");
            l.agency = jstr(o, "agency");
            l.color = jstr(o, "color");
            l.source_id = jstr(o, "source_id");
            l.source_url = jstr(o, "source_url");
            l.effective_date = jstr(o, "effective_date");
            l.freshness = freshness_of(l.effective_date, n.generated_at, l.source_id);
            l.geometry_kind = jstr(o, "geometry_kind");
            l.time_basis = jstr(o, "time_basis");
            l.route_type = jint(o, "route_type", 0);
            l.headway_sec = jint(o, "headway_sec", 0);
            l.travel_time_sec = jint(o, "travel_time_sec", 0);
            if (l.id.empty()) throw std::runtime_error("Hat kimliği boş.");
            if (l.code.empty()) l.code = l.id;
            if (l.name.empty()) l.name = l.code;
            n.lines.push_back(std::move(l));
        }

        // Duraklar / platformlar
        auto stops_it = j.find("stops");
        if (stops_it == j.end() || !stops_it->is_array())
            throw std::runtime_error("Ağ dosyasında stops dizisi yok.");
        n.stops.reserve(stops_it->size());
        for (const auto& o : *stops_it) {
            Stop s;
            s.id = jstr(o, "id");
            s.name = jstr(o, "name");
            s.code = jstr(o, "code");
            s.district = jstr(o, "district");
            s.source_id = jstr(o, "source_id");
            s.source_url = jstr(o, "source_url");
            s.point.lat = jdouble(o, "lat", std::numeric_limits<double>::quiet_NaN());
            s.point.lon = jdouble(o, "lon", std::numeric_limits<double>::quiet_NaN());
            if (s.id.empty()) throw std::runtime_error("Durak kimliği boş.");
            if (!valid_geo(s.point))
                throw std::runtime_error("Geçersiz durak koordinatı: " + s.id);
            s.modes = jstr_array(o, "modes");
            s.lines = jint_array(o, "lines");
            auto acc = o.find("accessible");
            if (acc != o.end() && !acc->is_null() && acc->is_boolean()) {
                s.accessible = acc->get<bool>();
                s.accessible_known = true;
                n.accessibility_available = true;
            }
            n.stops.push_back(std::move(s));
        }

        // Fiziksel istasyonlar: kaynakta güvenilir istasyon eşlemesi yok.
        // Aynı adlı farklı duraklar birleştirilmez; her durak kendi istasyonudur.
        n.physical_stations.reserve(n.stops.size());
        for (std::size_t i = 0; i < n.stops.size(); ++i) {
            PhysicalStation ps;
            ps.id = n.stops[i].id;
            ps.name = n.stops[i].name;
            ps.point = n.stops[i].point;
            n.physical_stations.push_back(std::move(ps));
            n.stops[i].station_id = n.stops[i].id;
        }

        // Servis desenleri
        auto pats_it = j.find("patterns");
        if (pats_it == j.end() || !pats_it->is_array())
            throw std::runtime_error("Ağ dosyasında patterns dizisi yok.");
        n.patterns.reserve(pats_it->size());
        for (const auto& o : *pats_it) {
            Pattern p;
            p.id = jstr(o, "id");
            p.direction = jstr(o, "direction");
            p.headsign = jstr(o, "headsign");
            p.shape_kind = jstr(o, "shape_kind");
            p.source_id = jstr(o, "source_id");
            p.time_basis = jstr(o, "time_basis");
            p.line = jint(o, "line", -1);
            p.stops = jint_array(o, "stops");
            p.edge_sec = jint_array(o, "edge_sec");
            p.shape = parse_shape(o);
            p.trips = jint(o, "trips", 0);
            p.first_dep = jint(o, "first_dep", -1);
            p.last_dep = jint(o, "last_dep", -1);
            p.headway_sec = jint(o, "headway_sec", 0);
            p.time_known = jbool(o, "time_known", false);
            p.service_ids = jstr_array(o, "service_ids");
            p.trips_by_service = jint_map(o, "trips_by_service");
            p.headway_by_service = jint_map(o, "headway_by_service");
            p.headway_basis = jstr(o, "headway_basis");
            p.service_valid = jbool(o, "service_valid", true);
            auto srange = o.find("service_range");
            if (srange != o.end() && srange->is_object()) {
                p.service_start = jstr(*srange, "start");
                p.service_end = jstr(*srange, "end");
            }
            if (p.id.empty()) throw std::runtime_error("Desen kimliği boş.");
            if (p.line < 0 || p.line >= static_cast<int>(n.lines.size()))
                throw std::runtime_error("Desenin hat indeksi geçersiz: " + p.id);
            if (p.stops.size() < 2)
                throw std::runtime_error("Desende en az iki durak gerekli: " + p.id);
            for (int si : p.stops) {
                if (si < 0 || si >= static_cast<int>(n.stops.size()))
                    throw std::runtime_error("Desen durak indeksi geçersiz: " + p.id);
            }
            if (p.edge_sec.size() != p.stops.size() - 1) {
                p.edge_sec.resize(p.stops.size() - 1, -1);
                p.time_known = false;
            }
            for (int sec : p.edge_sec) {
                if (sec < 0) { p.time_known = false; break; }
            }
            p.cum_sec.assign(p.stops.size(), -1);
            p.cum_sec[0] = 0;
            for (std::size_t i = 1; i < p.stops.size(); ++i) {
                if (p.cum_sec[i - 1] >= 0 && p.edge_sec[i - 1] >= 0)
                    p.cum_sec[i] = p.cum_sec[i - 1] + p.edge_sec[i - 1];
                else
                    p.cum_sec[i] = -1;
            }
            const std::string& basis = p.time_basis;
            const std::string& mode = n.lines[p.line].mode;
            p.time_estimated =
                basis.find("proportional") != std::string::npos ||
                basis.find("interpolated") != std::string::npos ||
                mode == "bus" || mode == "metrobus" || mode == "airport_bus";
            p.geometry_quality = geometry_quality_of(p.shape_kind);
            p.time_quality = pattern_time_quality(p, n.lines[p.line]);
            n.patterns.push_back(std::move(p));
        }

        // Servis takvimi (manifest.json) ve gün bazlı türetilmiş alanlar.
        n.service_calendar_available = n.load_service_calendar(path);
        for (Pattern& p : n.patterns) {
            if (p.service_ids.empty() || !n.service_calendar_available) continue;
            int found = 0;
            bool all_found = true;
            for (const std::string& sid : p.service_ids) {
                auto it = n.service_calendar_.find(sid);
                if (it == n.service_calendar_.end()) {
                    all_found = false;
                    continue;
                }
                ++found;
                for (int d = 0; d < 7; ++d) {
                    if (!it->second.days[d]) continue;
                    p.service_days[d] = true;
                    if (it->second.active_on_reference) p.reference_service_days[d] = true;
                    auto h = p.headway_by_service.find(sid);
                    if (h != p.headway_by_service.end() && h->second > 0 &&
                        (p.headway_by_day[d] == 0 || h->second < p.headway_by_day[d]))
                        p.headway_by_day[d] = h->second;
                }
            }
            p.service_info_known = found > 0 && all_found;
        }

        // Tarifeler (desen başına özet)
        n.schedules.reserve(n.patterns.size());
        for (std::size_t i = 0; i < n.patterns.size(); ++i) {
            const Pattern& p = n.patterns[i];
            Schedule s;
            s.pattern = static_cast<int>(i);
            s.first_dep = p.first_dep;
            s.last_dep = p.last_dep;
            s.headway_sec = p.headway_sec;
            s.basis = p.time_basis;
            s.time_known = p.time_known;
            s.time_estimated = p.time_estimated;
            n.schedules.push_back(std::move(s));
        }

        // Aktarmalar
        auto tr_it = j.find("transfers");
        if (tr_it != j.end() && tr_it->is_array()) {
            n.transfers.reserve(tr_it->size());
            for (const auto& o : *tr_it) {
                Transfer t;
                t.from = jint(o, "from", -1);
                t.to = jint(o, "to", -1);
                t.walk_m = jint(o, "walk_m", 0);
                t.duration_sec = jint(o, "duration_sec", 0);
                t.kind = jstr(o, "kind");
                t.note = jstr(o, "note");
                t.source_id = jstr(o, "source_id");
                t.source_url = jstr(o, "source_url");
                t.verified = jbool(o, "verified", false);
                t.source_type = transfer_source_type_of(t.source_id);
                t.verification = transfer_verification_of(t.source_id);
                t.confidence = transfer_confidence_of(t.source_id);
                if (t.from < 0 || t.from >= static_cast<int>(n.stops.size()) ||
                    t.to < 0 || t.to >= static_cast<int>(n.stops.size())) {
                    throw std::runtime_error("Aktarma durak indeksi geçersiz.");
                }
                if (t.duration_sec <= 0 && t.walk_m > 0)
                    t.duration_sec = std::max(1, static_cast<int>(
                        std::llround(static_cast<double>(t.walk_m) / kWalkMps)));
                if (t.verified) {
                    WalkEdge w;
                    w.from_stop = t.from;
                    w.to_stop = t.to;
                    w.walk_m = t.walk_m;
                    w.duration_sec = t.duration_sec;
                    w.kind = t.kind;
                    w.note = t.note;
                    w.source_id = t.source_id;
                    n.walk_edges.push_back(std::move(w));
                }
                n.transfers.push_back(std::move(t));
            }
        }

        // Sürüş kenarları (modelde ayrı; graf bunların indekslerini kullanır)
        for (std::size_t pi = 0; pi < n.patterns.size(); ++pi) {
            const Pattern& p = n.patterns[pi];
            for (std::size_t i = 0; i + 1 < p.stops.size(); ++i) {
                RideEdge r;
                r.pattern = static_cast<int>(pi);
                r.from_index = static_cast<int>(i);
                r.to_index = static_cast<int>(i + 1);
                r.from_stop = p.stops[i];
                r.to_stop = p.stops[i + 1];
                r.travel_sec = p.edge_sec[i];
                r.time_known = p.time_known && p.edge_sec[i] >= 0;
                r.time_estimated = p.time_estimated;
                n.ride_edges.push_back(std::move(r));
            }
        }

        // Kurumlar: kaynaklı hatlardan türetilir; ek bilgi uydurulmaz.
        std::set<std::string> agency_names;
        for (const auto& l : n.lines) {
            if (!l.agency.empty()) agency_names.insert(l.agency);
        }
        for (const auto& name : agency_names) {
            Agency a;
            a.id = name;
            a.name = name;
            n.agencies.push_back(std::move(a));
        }

        // Kapsam sayıları
        for (const auto& l : n.lines) n.lines_by_mode[l.mode]++;
        auto coverage = j.find("coverage");
        if (coverage != j.end() && coverage->is_object()) {
            n.candidate_transfers_not_used =
                jint(*coverage, "candidate_transfers_not_used", 0);
        }

        n.build_indices();
        n.build_graph();
        return n;
    } catch (const std::exception& e) {
        if (error) *error = e.what();
        Network empty;
        return empty;
    }
}

int Network::find_stop(const std::string& id) const {
    for (std::size_t i = 0; i < stops.size(); ++i)
        if (stops[i].id == id) return static_cast<int>(i);
    return -1;
}

bool Network::pattern_active_on_day(const Pattern& p, int day,
                                    const std::string& iso_date) const {
    if (day < 0 || day > 6) return false;
    // service_valid yalnız REFERANS tarihe göredir; tarihli sorgu kendi
    // aralığını aşağıda denetler. Eski (2024) tarife 2024 tarihli sorguda
    // kullanılabilmeli, 2026'da ise aralık dışı kaldığı için seçilmemeli.
    if (!p.service_info_known) return false;
    // Desenin birleşik geçerlilik aralığı (JSON service_range).
    if (!p.service_start.empty() && iso_date < p.service_start) return false;
    if (!p.service_end.empty() && iso_date > p.service_end) return false;
    for (const std::string& sid : p.service_ids) {
        auto it = service_calendar_.find(sid);
        if (it == service_calendar_.end()) continue;
        if (!it->second.days[day]) continue;                 // hafta günü
        if (iso_date < it->second.start || iso_date > it->second.end) continue;  // tarih aralığı
        auto tr = p.trips_by_service.find(sid);
        if (tr == p.trips_by_service.end() || tr->second <= 0) continue;  // o gün sefer yok
        return true;
    }
    return false;
}

bool Network::pattern_active_on_date(int pattern, const std::string& iso_date) const {
    if (pattern < 0 || pattern >= static_cast<int>(patterns.size())) return false;
    return pattern_active_on_day(patterns[pattern], weekday_of_date(iso_date), iso_date);
}

int Network::pattern_headway_on_day(int pattern, int day) const {
    if (pattern < 0 || pattern >= static_cast<int>(patterns.size())) return 0;
    const Pattern& p = patterns[pattern];
    if (day < 0) return p.headway_sec;
    if (day > 6) return 0;
    return p.headway_by_day[day];
}

bool Network::pattern_wait_seconds(int pattern, int index, int depart_min,
                                   const std::string& service_date, int& wait,
                                   bool& known, bool& estimated) const {
    wait = 0;
    known = true;
    estimated = false;
    if (pattern < 0 || pattern >= static_cast<int>(patterns.size())) return false;
    const int day = service_date.empty() ? -1 : weekday_of_date(service_date);
    if (!service_date.empty() && day < 0) return false;
    bool feasible = true;
    const bool ok = wait_seconds(patterns[pattern], index, depart_min * 60, true,
                                 day, wait, known, estimated, feasible);
    return ok && feasible;
}

int Network::pattern_trips_on_day(int pattern, int day) const {
    if (pattern < 0 || pattern >= static_cast<int>(patterns.size())) return 0;
    if (day < 0 || day > 6) return 0;
    const Pattern& p = patterns[pattern];
    int sum = 0;
    for (const std::string& sid : p.service_ids) {
        auto it = service_calendar_.find(sid);
        if (it == service_calendar_.end() || !it->second.days[day]) continue;
        auto tr = p.trips_by_service.find(sid);
        if (tr != p.trips_by_service.end()) sum += tr->second;
    }
    return sum;
}

std::vector<int> Network::lines_at_stop(int stop) const {
    if (stop < 0 || stop >= static_cast<int>(stop_lines_.size())) return {};
    return stop_lines_[stop];
}

std::vector<int> Network::stops_on_line(int line) const {
    std::vector<int> out;
    if (line < 0 || line >= static_cast<int>(line_patterns_.size())) return out;
    std::vector<char> seen(stops.size(), 0);
    for (int p : line_patterns_[line]) {
        for (int s : patterns[p].stops) {
            if (!seen[s]) { seen[s] = 1; out.push_back(s); }
        }
    }
    return out;
}

std::uint32_t Network::line_mode_bit(int line) const {
    if (line < 0 || line >= static_cast<int>(lines.size())) return 0u;
    return transit_mode_bit(lines[line].mode);
}

bool Network::line_allowed(int line, std::uint32_t mask) const {
    if (line < 0) return true;
    std::uint32_t bit = line_mode_bit(line);
    if (bit == 0u) return mask == kAllTransitModes;
    return (mask & bit) != 0u;
}

void Network::build_indices() {
    const std::size_t n = stops.size();
    name_norm_.resize(n);
    name_joined_.resize(n);
    name_tokens_.resize(n);
    stop_lines_.resize(n);
    stop_patterns_.resize(n);
    line_patterns_.resize(lines.size());

    for (std::size_t i = 0; i < n; ++i) {
        name_norm_[i] = normalize_key(stops[i].name);
        name_joined_[i] = name_norm_[i];
        auto toks = tokenize(name_norm_[i]);
        name_tokens_[i].reserve(toks.size());
        for (std::size_t t = 0; t < toks.size(); ++t) name_tokens_[i].push_back(toks[t]);
    }

    for (std::size_t pi = 0; pi < patterns.size(); ++pi) {
        const Pattern& p = patterns[pi];
        line_patterns_[p.line].push_back(static_cast<int>(pi));
        for (int s : p.stops) {
            stop_patterns_[s].push_back(static_cast<int>(pi));
            auto& ls = stop_lines_[s];
            if (std::find(ls.begin(), ls.end(), p.line) == ls.end())
                ls.push_back(p.line);
        }
    }

    // Durak modlarını hatlardan yeniden kur; JSON'daki mod listesi varsa
    // aynı kümede kalır. Aynı adlı duraklar birleştirilmez.
    for (std::size_t i = 0; i < n; ++i) {
        std::set<std::string> modes;
        for (int li : stop_lines_[i]) {
            if (li >= 0 && li < static_cast<int>(lines.size()))
                modes.insert(lines[li].mode);
        }
        if (!modes.empty()) {
            stops[i].modes.assign(modes.begin(), modes.end());
        }
        for (const auto& m : stops[i].modes) stops_by_mode[m]++;
        // JSON'daki hat listesini de birleştir (varsa).
        for (int li : stops[i].lines) {
            if (li >= 0 && li < static_cast<int>(lines.size()) &&
                std::find(stop_lines_[i].begin(), stop_lines_[i].end(), li) == stop_lines_[i].end()) {
                stop_lines_[i].push_back(li);
            }
        }
    }

    // Aynı durakta tekrar eden hatları temizle.
    for (auto& ls : stop_lines_) {
        std::sort(ls.begin(), ls.end());
        ls.erase(std::unique(ls.begin(), ls.end()), ls.end());
    }

    // Durak uzamsal ızgarası: konumdan konuma rotada yakın adaylar için.
    stop_grid_.clear();
    for (std::size_t i = 0; i < n; ++i) {
        if (!valid_geo(stops[i].point)) continue;
        stop_grid_[grid_key(stops[i].point.lat, stops[i].point.lon)]
            .push_back(static_cast<int>(i));
    }

    // Hizmet durumu: hiçbir hizmet deseninde bulunmayan durak rotalanabilir
    // değildir. Kayıt silinmez; aramada ayrıştırılır ve rota reddedilir.
    for (std::size_t i = 0; i < n; ++i) {
        stops[i].service_status = stop_patterns_[i].empty()
                                      ? ServiceStatus::NoServicePattern
                                      : ServiceStatus::InServicePattern;
    }

    // Aynı hat + yön + durak dizisini paylaşan desenler: GTFS'te farklı
    // service_id/trips pencereleri aynı rota kimliği altında birleşmiş
    // olabilir. Bunlar silinmez veya "mükerrer" diye atılmaz; yalnız işaretlenir
    // ve alternatif rota tekrarını önlemek için kullanılır.
    pattern_same_stops_.assign(patterns.size(), 0);
    duplicate_stop_groups_ = 0;
    std::map<std::string, std::vector<int>> same_stops;
    for (std::size_t pi = 0; pi < patterns.size(); ++pi) {
        const Pattern& p = patterns[pi];
        std::string key = std::to_string(p.line) + "|" + p.direction + "|";
        for (int s : p.stops) key += std::to_string(s) + ",";
        same_stops[key].push_back(static_cast<int>(pi));
    }
    for (const auto& [key, idxs] : same_stops) {
        (void)key;
        if (idxs.size() < 2) continue;
        ++duplicate_stop_groups_;
        for (int pi : idxs) pattern_same_stops_[pi] = 1;
    }
}

void Network::build_graph() {
    const int n = static_cast<int>(stops.size());
    hub_fresh_.assign(n, -1);
    hub_ridden_.assign(n, -1);
    ride_state_.assign(patterns.size(), {});

    int next = 0;
    for (int i = 0; i < n; ++i) hub_fresh_[i] = next++;
    for (int i = 0; i < n; ++i) hub_ridden_[i] = next++;
    for (std::size_t p = 0; p < patterns.size(); ++p) {
        ride_state_[p].resize(patterns[p].stops.size());
        for (std::size_t i = 0; i < patterns[p].stops.size(); ++i)
            ride_state_[p][i] = next++;
    }
    adj_.assign(next, {});
    edges_.clear();
    edges_.reserve(static_cast<std::size_t>(next) * 2);

    auto add_edge = [&](int from, int to, std::uint8_t kind, int line, int pattern,
                        int pidx, int travel_sec, int walk_m, bool known, bool estimated,
                        TransferConfidence confidence = TransferConfidence::Unknown) {
        GEdge e;
        e.to = to;
        e.kind = kind;
        e.line = line;
        e.pattern = pattern;
        e.pattern_index = pidx;
        e.travel_sec = travel_sec;
        e.walk_m = walk_m;
        e.time_known = known;
        e.time_estimated = estimated;
        e.confidence = confidence;
        int id = static_cast<int>(edges_.size());
        edges_.push_back(e);
        adj_[from].push_back(id);
    };

    for (std::size_t p = 0; p < patterns.size(); ++p) {
        const Pattern& pat = patterns[p];
        const int line = pat.line;
        for (std::size_t i = 0; i < pat.stops.size(); ++i) {
            const int stop = pat.stops[i];
            const int rs = ride_state_[p][i];
            add_edge(hub_fresh_[stop], rs, 0, line, static_cast<int>(p),
                     static_cast<int>(i), -1, 0, true, false);
            add_edge(hub_ridden_[stop], rs, 1, line, static_cast<int>(p),
                     static_cast<int>(i), -1, 0, true, false);
            add_edge(rs, hub_ridden_[stop], 2, line, static_cast<int>(p),
                     static_cast<int>(i), -1, 0, true, false);
            if (i + 1 < pat.stops.size()) {
                const int travel = pat.edge_sec[i];
                add_edge(rs, ride_state_[p][i + 1], 3, line, static_cast<int>(p),
                         static_cast<int>(i), travel, 0,
                         pat.time_known && travel >= 0, pat.time_estimated);
            }
        }
    }

    for (const auto& t : transfers) {
        if (!t.verified || t.from == t.to) continue;
        int duration = t.duration_sec;
        if (duration <= 0) duration = std::max(1, static_cast<int>(
            std::llround(static_cast<double>(t.walk_m) / kWalkMps)));
        const bool known = t.walk_m > 0 || duration > 0;
        // Yürüme süresi mesafeden türetilmiştir; kaynaklı bir yürüme süresi
        // olmadığı için tahmini olarak işaretlenir.
        add_edge(hub_fresh_[t.from], hub_fresh_[t.to], 4, -1, -1, -1,
                 duration, t.walk_m, known, true, t.confidence);
        add_edge(hub_ridden_[t.from], hub_ridden_[t.to], 4, -1, -1, -1,
                 duration, t.walk_m, known, true, t.confidence);
    }

    graph_ready_ = true;
}

// ============================================================================
// Arama
// ============================================================================
namespace {

// Sorgu kelimesi bir ulaşım türünü mü anlatıyor? ("metro", "vapur", ...)
std::string mode_word(const std::string& t) {
    if (t == "metro" || t == "subway") return "metro";
    if (t == "marmaray") return "marmaray";
    if (t == "metrobus") return "metrobus";
    if (t == "tramvay" || t == "tram") return "tram";
    if (t == "vapur" || t == "feribot" || t == "ferry") return "ferry";
    if (t == "funikuler") return "funicular";
    if (t == "teleferik") return "cable_car";
    if (t == "otobus" || t == "bus") return "bus";
    if (t == "havalimani" || t == "havaist" || t == "hava") return "airport_bus";
    return {};
}

// Yazım hatası olan tür adı ("marmary") da tür filtresi sayılır.
std::string mode_word_fuzzy(const std::string& t) {
    if (t.size() < 4) return {};
    static const char* modes[] = {"marmaray", "metrobus", "metro", "tramvay",
                                  "vapur", "funikuler", "teleferik", "otobus"};
    for (const char* m : modes) {
        const std::string ms(m);
        if (std::abs(static_cast<int>(ms.size()) - static_cast<int>(t.size())) > 2) continue;
        if (damerau_distance(t, ms, t.size() <= 5 ? 1 : 2) >= 0) return ms;
    }
    return {};
}

std::string no_spaces(const std::string& s) {
    std::string out;
    out.reserve(s.size());
    for (char c : s)
        if (c != ' ') out += c;
    return out;
}

} // namespace

std::vector<StopSearchHit> Network::search(const std::string& query, std::size_t limit) const {
    std::vector<StopSearchHit> hits;
    const std::string q = normalize_key(query);
    if (q.empty()) return hits;
    const auto qtoks_da = tokenize(q);
    std::vector<std::string> qtoks(qtoks_da.begin(), qtoks_da.end());
    if (qtoks.empty()) return hits;
    const std::string qjoined = no_spaces(q);
    const bool allow_fuzzy = q.size() >= 3 && qtoks.size() <= 5;
    std::vector<std::string> qmodes;
    for (const std::string& t : qtoks) {
        std::string m = mode_word(t);
        if (m.empty()) m = mode_word_fuzzy(t);
        if (!m.empty() && std::find(qmodes.begin(), qmodes.end(), m) == qmodes.end())
            qmodes.push_back(m);
    }

    for (std::size_t i = 0; i < stops.size(); ++i) {
        const Stop& s = stops[i];
        const std::string& nn = name_norm_[i];
        // Sorgu bir ulaşım türünü açıkça söylüyorsa yalnız o türdeki
        // duraklar değerlendirilir ("Sancaktepe Metro" -> M5).
        if (!qmodes.empty()) {
            bool mode_ok = false;
            for (int li : stop_lines_[i]) {
                if (li < 0 || li >= static_cast<int>(lines.size())) continue;
                for (const std::string& m : qmodes)
                    if (lines[li].mode == m) { mode_ok = true; break; }
                if (mode_ok) break;
            }
            if (!mode_ok) continue;
        }
        int best = 0;
        MatchKind kind = MatchKind::Substring;

        if (nn == q) { best = 1000; kind = MatchKind::ExactName; }
        else if (s.id == query || normalize_key(s.id) == q) { best = 960; kind = MatchKind::ExactId; }
        else if (!qjoined.empty() && nn.rfind(q, 0) == 0) { best = 940; kind = MatchKind::NamePrefix; }
        else if (qjoined.size() >= 3 && no_spaces(nn) == qjoined) { best = 990; kind = MatchKind::ExactName; }

        if (best == 0) {
            int matched = 0, sum = 0, strong = 0;
            for (std::size_t ti = 0; ti < qtoks.size(); ++ti) {
                const std::string& qt = qtoks[ti];
                int best_tok = 0;
                bool is_strong = false;
                // Ad kelimeleri
                for (const auto& tok : name_tokens_[i]) {
                    if (tok == qt) { best_tok = std::max(best_tok, 1000); is_strong = true; }
                    else if (tok.rfind(qt, 0) == 0) { best_tok = std::max(best_tok, 900); }
                    else if (allow_fuzzy && qt.size() >= 4 &&
                             std::abs(static_cast<int>(tok.size()) - static_cast<int>(qt.size())) <= 2) {
                        const int maxd = qt.size() <= 5 ? 1 : 2;
                        const int d = damerau_distance(qt, tok, maxd);
                        if (d >= 0) best_tok = std::max(best_tok, 620 - d * 60);
                    }
                }
                // Hat kodu / türü
                if (best_tok < 900) {
                    std::string want_mode = mode_word(qt);
                    if (want_mode.empty()) want_mode = mode_word_fuzzy(qt);
                    for (int li : stop_lines_[i]) {
                        if (li < 0 || li >= static_cast<int>(lines.size())) continue;
                        const Line& l = lines[li];
                        const std::string lc = normalize_key(l.code);
                        if (lc == qt) { best_tok = std::max(best_tok, 900); is_strong = true; }
                        else if (lc.rfind(qt, 0) == 0) best_tok = std::max(best_tok, 860);
                        if (!want_mode.empty() && l.mode == want_mode) {
                            best_tok = std::max(best_tok, 800);
                            is_strong = true;
                        }
                        if (allow_fuzzy && qt.size() >= 4) {
                            const int d = damerau_distance(qt, lc, 1);
                            if (d >= 0) best_tok = std::max(best_tok, 600 - d * 60);
                        }
                    }
                }
                if (best_tok == 0 && !s.district.empty() &&
                    normalize_key(s.district).find(qt) != std::string::npos)
                    best_tok = 700;
                if (best_tok == 0) { matched = -1; break; }
                ++matched;
                sum += best_tok;
                if (is_strong) ++strong;
            }
            if (matched == static_cast<int>(qtoks.size()) && matched > 0) {
                if (qtoks.size() == 1) {
                    // Tek kelime: ad içinde geçme ve zayıf sonuçlar da kabul.
                    best = sum + (sum >= 900 ? 40 : 0);
                    kind = sum >= 900 ? MatchKind::TokenPrefix : MatchKind::Substring;
                } else {
                    best = sum / matched + 40 * matched + 20 * strong;
                    kind = MatchKind::TokenPrefix;
                }
            }
        }
        if (best == 0 && allow_fuzzy && qtoks.size() == 1) {
            // Tek kelime yazım hatası: yalnız ad tokenları üzerinde.
            int best_d = 99;
            for (const auto& tok : name_tokens_[i]) {
                if (std::abs(static_cast<int>(tok.size()) - static_cast<int>(q.size())) > 2) continue;
                const int d = damerau_distance(q, tok, q.size() <= 5 ? 1 : 2);
                if (d >= 0 && d < best_d) best_d = d;
            }
            if (best_d < 99) { best = 620 - best_d * 60; kind = MatchKind::Fuzzy; }
        }
        if (best == 0 && q.size() >= 3 && nn.find(q) != std::string::npos) {
            best = 760; kind = MatchKind::Substring;
        }

        if (best > 0)
            hits.push_back({static_cast<int>(i), best, kind, !stop_patterns_[i].empty()});
    }

    // Servis desenine bağlı duraklar önce; bağlı olmayan kayıtlar gizlenmez,
    // aynı listede sonra gösterilir.
    std::sort(hits.begin(), hits.end(), [&](const StopSearchHit& a, const StopSearchHit& b) {
        if (a.routable != b.routable) return a.routable;
        if (a.score != b.score) return a.score > b.score;
        const std::string& na = stops[a.stop].name;
        const std::string& nb = stops[b.stop].name;
        if (na != nb) return na < nb;
        return stops[a.stop].id < stops[b.stop].id;
    });
    if (hits.size() > limit) hits.resize(limit);
    return hits;
}

// ============================================================================
// Tarife yardımcıları
// ============================================================================
bool Network::pattern_estimated(const Pattern& p) const {
    return p.time_estimated;
}

int Network::pattern_travel_sec(const Pattern& p, int index) const {
    if (index < 0 || index >= static_cast<int>(p.edge_sec.size())) return -1;
    return p.edge_sec[index];
}

// Bekleme modeli:
//  * Kesin tarife (first_dep/last_dep + cum + sıklık) yalnız kalkış saati
//    verildiğinde ve o gün referans-tarih servisi gerçekten çalışıyorsa
//    kullanılır. first_dep/last_dep referans tarihe aittir; hafta sonuna
//    uygulanmaz.
//  * Aksi halde gün bazlı sıklıktan ortalama bekleme = headway/2 alınır.
//    Bu, "yolcu sefere rastgele varır" varsayımıdır ve TAHMİNİ olarak
//    işaretlenir; tarife saati diye sunulmaz.
//  * Sıklık bilinmiyorsa bekleme uydurulmaz: 0 ve "bilinmiyor".
bool Network::wait_seconds(const Pattern& p, int index, int current_time,
                           bool time_dependent, int service_day, int& wait,
                           bool& known, bool& estimated, bool& feasible) const {
    wait = 0;
    known = true;
    estimated = false;
    feasible = true;
    if (index < 0 || index >= static_cast<int>(p.stops.size())) {
        if (time_dependent) feasible = false;
        return !time_dependent;
    }
    const int hw = service_day >= 0 ? p.headway_by_day[service_day] : p.headway_sec;
    const int cum = (index < static_cast<int>(p.cum_sec.size())) ? p.cum_sec[index] : -1;
    // Tarife saatleri yalnız referans-tarih servisine aitse kesin kabul edilir;
    // "all_services" temelli sıklık saat garantisi vermez.
    const bool timetable_basis_ok =
        p.headway_basis.empty() || p.headway_basis == "reference_date_service";
    const bool exact_day =
        (service_day < 0 || p.reference_service_days[service_day]) &&
        timetable_basis_ok;
    if (time_dependent && exact_day && p.time_known && cum >= 0 &&
        p.first_dep >= 0 && hw > 0) {
        const int first = p.first_dep + cum;
        const int last = p.last_dep >= 0 ? p.last_dep + cum : -1;
        const int t = current_time;
        if (last >= 0 && t > last) { feasible = false; return false; }
        if (t <= first) {
            wait = first - t;
        } else {
            const int k = (t - first + hw - 1) / hw;
            const int next = first + k * hw;
            if (last >= 0 && next > last) { feasible = false; return false; }
            wait = next - t;
        }
        return true;
    }
    if (time_dependent && exact_day && p.first_dep >= 0 && cum >= 0 && p.time_known) {
        const int first = p.first_dep + cum;
        if (current_time <= first) {
            wait = first - current_time;
            return true;
        }
        // Tek seferlik tarife; sonraki sefer bilinmiyor.
        wait = 0;
        known = false;
        return true;
    }
    if (hw > 0) {
        wait = hw / 2;
        // Süre kaynaklı değil, sıklıktan türetilmiş ortalama bekleme.
        estimated = true;
        return true;
    }
    wait = 0;
    known = false;
    return true;
}

// ============================================================================
// Dijkstra + leksikografik maliyet
// ============================================================================
namespace {

enum CostIndex : int {
    CTime = 0,
    CTransfers = 1,
    CWalk = 2,
    CRides = 3,
    CStops = 4,
    CUncertainty = 5,
    CCount = 6
};

using CostVec = std::array<int, CCount>;

std::array<int, CCount> cost_order(QueryMode mode) {
    switch (mode) {
        case QueryMode::FewestTransfers:
            return {CTransfers, CTime, CWalk, CRides, CStops, CUncertainty};
        case QueryMode::FewestWalking:
            return {CWalk, CTime, CTransfers, CRides, CStops, CUncertainty};
        case QueryMode::FewestRides:
            return {CRides, CTime, CTransfers, CWalk, CStops, CUncertainty};
        default:
            return {CTime, CTransfers, CWalk, CRides, CStops, CUncertainty};
    }
}

bool cost_better(const CostVec& a, const CostVec& b, const std::array<int, CCount>& order) {
    for (int idx : order) {
        if (a[idx] != b[idx]) return a[idx] < b[idx];
    }
    return false;
}

bool cost_equal(const CostVec& a, const CostVec& b) {
    for (int i = 0; i < CCount; ++i) if (a[i] != b[i]) return false;
    return true;
}

CostVec inf_cost() {
    CostVec v{};
    v.fill(kInf);
    return v;
}

struct Label {
    int state = -1;
    CostVec cost = inf_cost();
    int clock = 0;
};

struct LabelCmp {
    std::array<int, CCount> order{};
    bool operator()(const Label& a, const Label& b) const {
        // priority_queue max-heap: a'nın önceliği b'den düşükse true.
        return cost_better(b.cost, a.cost, order);
    }
};

} // namespace

RoutePlan Network::route_once(int from, int to, const RouteQuery& query,
                              const std::vector<double>& pattern_penalty) const {
    RoutePlan fail;
    fail.found = false;
    fail.error = "Rota bulunamadı.";
    if (!graph_ready_) {
        fail.error = "Tam ağ grafiği hazır değil.";
        return fail;
    }
    const int n = static_cast<int>(stops.size());
    if (from < 0 || from >= n || to < 0 || to >= n) {
        fail.error = "Başlangıç veya varış durağı geçersiz.";
        return fail;
    }
    if (from == to) {
        fail.error = "Başlangıç ve varış aynı durak.";
        return fail;
    }
    // Hizmet deseni olmayan durak için graf araması yapılmaz: sahte rota üretilmez.
    if (!stop_routable(from) || !stop_routable(to)) {
        fail.error = "Seçilen durak kaydında kullanılabilir servis deseni bulunmuyor; "
                     "bu duraktan toplu taşıma rotası hesaplanamaz.";
        return fail;
    }

    // Tarihli sorgu: o gün gerçekten çalıştığı kanıtlanmamış desen kullanılmaz.
    const int service_day = query.service_date.empty()
                                ? -1
                                : weekday_of_date(query.service_date);
    if (!query.service_date.empty() && service_day < 0) {
        fail.error = "Hizmet tarihi geçersiz; YYYY-MM-DD biçiminde verilmeli.";
        return fail;
    }
    if (service_day >= 0 && !service_calendar_available) {
        fail.error = "Servis takvimi (manifest.json service_calendar) yüklenemedi; "
                     "tarihli rota üretilemez.";
        return fail;
    }
    std::vector<char> day_ok(patterns.size(), 1);
    if (service_day >= 0) {
        for (std::size_t pi = 0; pi < patterns.size(); ++pi)
            day_ok[pi] = pattern_active_on_day(patterns[pi], service_day,
                                               query.service_date)
                             ? 1
                             : 0;
        auto stop_has_active = [&](int s) {
            if (s < 0 || s >= n) return false;
            for (int p : stop_patterns_[s])
                if (p >= 0 && p < static_cast<int>(day_ok.size()) && day_ok[p]) return true;
            return false;
        };
        if (!stop_has_active(from) || !stop_has_active(to)) {
            fail.error = "Seçilen durak " + query.service_date +
                         " tarihinde çalışan bir servis desenine bağlı değil.";
            return fail;
        }
    }

    // Kalkış saati verildiğinde bütün desteklenen modlar zaman bağımlı
    // çalışır; kullanıcı saat seçimi sessizce yok sayılmaz.
    const bool time_dependent = query.depart >= 0;
    const int start_state = hub_fresh_[from];
    const int goal_fresh = hub_fresh_[to];
    const int goal_ridden = hub_ridden_[to];
    const std::array<int, CCount> order = cost_order(query.mode);
    const int state_count = static_cast<int>(adj_.size());

    std::vector<CostVec> dist(state_count, inf_cost());
    std::vector<int> dist_clock(state_count, kInf);
    std::vector<int> parent_state(state_count, -1);
    std::vector<int> parent_edge(state_count, -1);
    std::vector<int> parent_wait(state_count, 0);
    std::vector<std::uint8_t> parent_wait_flags(state_count, 0);

    CostVec start_cost{};
    start_cost.fill(0);
    const int start_clock = time_dependent ? query.depart * 60 : 0;
    start_cost[CTime] = start_clock;
    dist[start_state] = start_cost;
    dist_clock[start_state] = start_clock;

    std::priority_queue<Label, std::vector<Label>, LabelCmp> pq(LabelCmp{order});
    pq.push(Label{start_state, start_cost, start_clock});
    int goal_state = -1;

    while (!pq.empty()) {
        Label lab = pq.top();
        pq.pop();
        if (!cost_equal(lab.cost, dist[lab.state])) continue;
        if (lab.clock != dist_clock[lab.state]) continue;
        if (lab.state == goal_fresh || lab.state == goal_ridden) {
            goal_state = lab.state;
            break;
        }

        for (int eid : adj_[lab.state]) {
            const GEdge& e = edges_[eid];
            if ((e.kind == 0 || e.kind == 1 || e.kind == 3) &&
                !line_allowed(e.line, query.mode_mask)) continue;
            if ((e.kind == 0 || e.kind == 1) && service_day >= 0 &&
                (e.pattern < 0 || !day_ok[e.pattern]))
                continue;
            if (e.kind == 4 && e.walk_m > query.max_walk_m) continue;

            CostVec nc = lab.cost;
            int nclock = lab.clock;
            int wait = 0;
            bool wknown = true, westimated = false, feasible = true;

            if (e.kind == 0 || e.kind == 1) {
                const Pattern& p = patterns[e.pattern];
                if (!wait_seconds(p, e.pattern_index, lab.clock, time_dependent,
                                  service_day, wait, wknown, westimated, feasible))
                    continue;
                if (!feasible) continue;
                if (!wknown) {
                    nc[CUncertainty] += 2;
                    // Beklemesi bilinmeyen biniş "bedava" sayılmaz; sıralama
                    // için belirsizlik maliyeti eklenir (süreye yazılmaz).
                    nc[CTime] += kUnknownWaitSec;
                } else if (westimated) {
                    nc[CUncertainty] += 1;
                }
                if (e.kind == 1) {
                    // Yeniden biniş: araç değiştirme için asgari süre. Bu,
                    // aktarma sayısını sınırlamaz; yalnız gerçek zaman
                    // maliyetini temsil eder ve bildirilen süreye de dahildir.
                    wait += kMinTransferSec;
                    westimated = true;
                    nc[CTransfers] += 1;
                }
                nc[CTime] += wait;
                nclock += wait;
            } else if (e.kind == 2) {
                // İniş ücretsiz; aktarma sonraki binişte sayılır.
            } else if (e.kind == 3) {
                const int actual = e.travel_sec >= 0 ? e.travel_sec : kUnknownTravelSec;
                double pen = 1.0;
                if (e.pattern >= 0 && e.pattern < static_cast<int>(pattern_penalty.size()))
                    pen = std::max(1.0, pattern_penalty[e.pattern]);
                const int penalized = static_cast<int>(std::llround(actual * pen));
                nc[CTime] += penalized;
                nclock += actual;
                nc[CRides] += 1;
                nc[CStops] += 1;
                if (!e.time_known) nc[CUncertainty] += 2;
                else if (e.time_estimated) nc[CUncertainty] += 1;
            } else if (e.kind == 4) {
                const int actual = e.travel_sec >= 0 ? e.travel_sec : kUnknownTravelSec;
                nc[CTime] += actual;
                nclock += actual;
                nc[CWalk] += e.walk_m;
                nc[CStops] += 1;
                if (!e.time_known) nc[CUncertainty] += 2;
                else if (e.time_estimated) nc[CUncertainty] += 1;
                // Aktarma güveni: resmî liste temel belirsizlikte kalır,
                // küratörlü eşleştirme ve kaynağı bilinmeyen bağlantı daha
                // yüksek belirsizlik taşır (son sıralama ölçütü).
                if (e.confidence == TransferConfidence::CuratedMapping) nc[CUncertainty] += 1;
                else if (e.confidence == TransferConfidence::Unknown) nc[CUncertainty] += 2;
            }

            const bool better = cost_better(nc, dist[e.to], order) ||
                                (cost_equal(nc, dist[e.to]) && nclock < dist_clock[e.to]);
            if (better) {
                dist[e.to] = nc;
                dist_clock[e.to] = nclock;
                parent_state[e.to] = lab.state;
                parent_edge[e.to] = eid;
                parent_wait[e.to] = wait;
                parent_wait_flags[e.to] =
                    static_cast<std::uint8_t>((wknown ? 1u : 0u) | (westimated ? 2u : 0u));
                pq.push(Label{e.to, nc, nclock});
            }
        }
    }

    if (goal_state < 0) {
        fail.error = "Seçili modlar ve kullanılabilir aktarma kayıtlarıyla rota bulunamadı.";
        return fail;
    }
    return reconstruct(start_state, goal_state, parent_state, parent_edge,
                       parent_wait, parent_wait_flags);
}

RoutePlan Network::reconstruct(int start_state, int goal_state,
                               const std::vector<int>& parent_state,
                               const std::vector<int>& parent_edge,
                               const std::vector<int>& parent_wait,
                               const std::vector<std::uint8_t>& parent_wait_flags) const {
    RoutePlan plan;
    plan.found = false;
    std::vector<int> states;
    std::vector<int> edge_path;
    int cur = goal_state;
    states.push_back(cur);
    while (cur != start_state) {
        int pe = parent_edge[cur];
        if (pe < 0) {
            plan.error = "Rota geri izleme hatası.";
            return plan;
        }
        edge_path.push_back(pe);
        cur = parent_state[cur];
        if (cur < 0) {
            plan.error = "Rota geri izleme hatası.";
            return plan;
        }
        states.push_back(cur);
    }
    std::reverse(edge_path.begin(), edge_path.end());
    std::reverse(states.begin(), states.end());

    const int n = static_cast<int>(stops.size());
    auto state_stop = [&](int state) -> int {
        if (state >= 0 && state < n) return state;
        if (state >= n && state < 2 * n) return state - n;
        return -1;
    };

    auto finish_ride = [&](RouteLegPlan& current, bool& active) {
        if (active) {
            plan.legs.push_back(current);
            current = RouteLegPlan{};
            active = false;
        }
    };

    RouteLegPlan current;
    bool active = false;
    bool after_ride_alight = false;
    bool any_ride = false;
    int transfers = 0;
    int ride_segments = 0;
    int walk_legs = 0;

    for (std::size_t i = 0; i < edge_path.size(); ++i) {
        const GEdge& e = edges_[edge_path[i]];
        const int to_state = states[i + 1];
        const int from_state = states[i];

        if (e.kind == 0 || e.kind == 1) {
            finish_ride(current, active);
            const Pattern& p = patterns[e.pattern];
            const int stop = p.stops[e.pattern_index];
            if (after_ride_alight) {
                RouteLegPlan t;
                t.transfer = true;
                t.walk = false;
                t.from_stop = stop;
                t.to_stop = stop;
                t.time_known = true;
                t.time_estimated = false;
                t.note = "Aynı durakta aktarma.";
                plan.legs.push_back(std::move(t));
            }
            const int wait = parent_wait[to_state];
            const std::uint8_t flags = parent_wait_flags[to_state];
            const bool wknown = (flags & 1u) != 0u;
            const bool west = (flags & 2u) != 0u;
            current = RouteLegPlan{};
            current.transfer = false;
            current.walk = false;
            current.line = e.line;
            current.pattern = e.pattern;
            current.from_stop = stop;
            current.to_stop = stop;
            current.from_index = e.pattern_index;
            current.to_index = e.pattern_index;
            current.ride_segments = 0;
            current.wait_sec = wait;
            current.transfer_overhead_sec = e.kind == 1 ? kMinTransferSec : 0;
            current.travel_sec = 0;
            current.time_known = wknown && p.time_known;
            current.time_estimated = west || p.time_estimated;
            current.stops.push_back(stop);
            current.note = "";
            active = true;
            any_ride = true;
            after_ride_alight = false;
            if (e.kind == 1) ++transfers;
        } else if (e.kind == 3) {
            if (!active) {
                plan.error = "Sürüş kenarı biniş olmadan geldi.";
                return plan;
            }
            const Pattern& p = patterns[e.pattern];
            const int next_index = e.pattern_index + 1;
            if (next_index < 0 || next_index >= static_cast<int>(p.stops.size())) {
                plan.error = "Desen indeksi geçersiz.";
                return plan;
            }
            current.to_stop = p.stops[next_index];
            current.to_index = next_index;
            current.stops.push_back(current.to_stop);
            current.ride_segments += 1;
            if (e.travel_sec >= 0) current.travel_sec += e.travel_sec;
            else current.time_known = false;
            current.time_known = current.time_known && e.time_known;
            current.time_estimated = current.time_estimated || e.time_estimated;
            ++ride_segments;
        } else if (e.kind == 2) {
            finish_ride(current, active);
            after_ride_alight = true;
        } else if (e.kind == 4) {
            finish_ride(current, active);
            after_ride_alight = false;
            const int fs = state_stop(from_state);
            const int ts = state_stop(to_state);
            bool next_is_board = false;
            if (i + 1 < edge_path.size()) {
                const GEdge& ne = edges_[edge_path[i + 1]];
                next_is_board = (ne.kind == 0 || ne.kind == 1);
            }
            RouteLegPlan t;
            t.transfer = any_ride && next_is_board;
            t.walk = true;
            t.transfer_confidence = e.confidence;
            t.from_stop = fs;
            t.to_stop = ts;
            t.walk_m = e.walk_m;
            t.travel_sec = e.travel_sec >= 0 ? e.travel_sec : 0;
            t.time_known = e.time_known;
            t.time_estimated = true;
            std::ostringstream note;
            // Aktarma kaynağı olduğu gibi yazılır; "doğrulanmış" denmez.
            note << transfer_confidence_label(e.confidence) << " · " << e.walk_m << " m";
            if (e.walk_m == 0) note << " (aynı istasyon içi)";
            if (e.travel_sec > 0)
                note << " · " << (e.travel_sec + 30) / 60 << " dk yürüme (tahmini)";
            t.note = note.str();
            plan.legs.push_back(std::move(t));
            ++walk_legs;
        }
    }
    finish_ride(current, active);

    plan.transfers = transfers;
    plan.ride_segments = ride_segments;
    plan.service_point_visits = 1 + ride_segments + walk_legs;
    plan.walk_m = 0;
    plan.time_sec = 0;
    plan.time_known = true;
    plan.time_estimated = false;
    std::set<std::string> names;

    const int start_stop = state_stop(start_state);
    if (start_stop >= 0 && start_stop < n) names.insert(stops[start_stop].name);

    for (auto& leg : plan.legs) {
        if (leg.walk) {
            plan.walk_m += leg.walk_m;
            plan.time_sec += leg.travel_sec;
            plan.time_known = plan.time_known && leg.time_known;
            plan.time_estimated = plan.time_estimated || leg.time_estimated;
            if (leg.to_stop >= 0 && leg.to_stop < n) names.insert(stops[leg.to_stop].name);
        } else if (leg.ride_segments > 0) {
            plan.time_sec += leg.wait_sec + leg.travel_sec;
            plan.time_known = plan.time_known && leg.time_known;
            plan.time_estimated = plan.time_estimated || leg.time_estimated;
            for (int si : leg.stops) {
                if (si >= 0 && si < n) names.insert(stops[si].name);
            }
            // Hat/desen notu
            if (leg.line >= 0 && leg.line < static_cast<int>(lines.size())) {
                const Line& ln = lines[leg.line];
                const Pattern& p = patterns[leg.pattern];
                std::ostringstream note;
                if (p.time_basis.find("proportional") != std::string::npos) {
                    note << "Resmî toplam süre, durak mesafelerine göre oranlandı (tahmini).";
                } else if (p.time_basis.find("2024") != std::string::npos) {
                    note << "2024 GTFS tarifesi; güncel seferlerle doğrulanmalı.";
                } else if (ln.mode == "bus" || ln.mode == "metrobus" ||
                           ln.mode == "airport_bus") {
                    note << "GTFS 2026 zaman noktaları; ara durak süreleri enterpole (tahmini).";
                } else {
                    note << "Kaynaklı tarife/durak süresi.";
                }
                if (leg.wait_sec > 0) {
                    note << " Bekleme " << (leg.wait_sec + 30) / 60 << " dk";
                    if (leg.time_estimated) note << " (tahmini)";
                    else note << " (tarife)";
                    if (leg.transfer_overhead_sec > 0)
                        note << "; aktarma i\xc3\xa7in en az "
                             << leg.transfer_overhead_sec / 60
                             << " dk ara\xc3\xa7 de\xc4\x9fi\xc5\x9ftirme s\xc3\xbcresi dahil (varsay\xc4\xb1m)";
                } else if (!leg.time_known) {
                    note << " Bekleme süresi bilinmiyor (sefer tarifesi yok).";
                }
                if (!leg.time_known) note << " Bazı ara durak süreleri bilinmiyor.";
                leg.note = note.str();
            }
        }
    }
    plan.unique_named_stations = static_cast<int>(names.size());
    if (!plan.time_known) {
        plan.note = "Bazı süreler bilinmiyor; toplam süre güvenilir değildir.";
    } else if (plan.time_estimated) {
        plan.note = "Süre kısmen tahminidir; bacak notlarına bakın.";
    } else {
        plan.note = "Süre kaynaklı tarife/geometri verilerinden hesaplandı.";
    }
    plan.found = !plan.legs.empty();
    if (!plan.found) plan.error = "Rota bulunamadı.";
    return plan;
}

// ============================================================================
// Genel rota arayüzü
// ============================================================================
std::vector<RoutePlan> Network::routes(int from, int to, const RouteQuery& query) const {
    std::vector<RoutePlan> out;
    RoutePlan primary;
    if (query.mode == QueryMode::Accessible) {
        primary.error = accessibility_available
                            ? "Erişilebilir rota henüz etkin değil."
                            : "Erişilebilirlik verisi yok; bu mod güvenilir biçimde desteklenmiyor.";
        out.push_back(primary);
        return out;
    }
    if (query.mode == QueryMode::Balanced || query.mode == QueryMode::Comfort ||
        query.mode == QueryMode::FewestStops) {
        primary.error = "Bu rota modu tam ağ profilinde desteklenmiyor.";
        out.push_back(primary);
        return out;
    }

    std::vector<double> penalty(patterns.size(), 1.0);
    primary = route_once(from, to, query, penalty);
    out.push_back(primary);
    if (!primary.found || query.alternatives <= 1) return out;

    std::vector<std::string> signatures;
    signatures.push_back(signature_of(primary));
    std::vector<RoutePlan> alts;
    const int attempts = std::max(4, query.alternatives * 4);
    for (int attempt = 0; attempt < attempts && static_cast<int>(alts.size()) < query.alternatives - 1; ++attempt) {
        // Kullanılan desenleri ve hatları yumuşak cezalandır: kenar dışlama
        // değil, gerçek bir ağırlık değişimi. K-en kısa yol iddiası yoktur.
        for (const auto& leg : primary.legs) {
            if (leg.walk || leg.pattern < 0) continue;
            penalty[leg.pattern] *= 2.0;
            if (leg.line >= 0 && leg.line < static_cast<int>(line_patterns_.size())) {
                for (int p : line_patterns_[leg.line]) penalty[p] *= 1.35;
            }
        }
        for (const auto& alt : alts) {
            for (const auto& leg : alt.legs) {
                if (leg.walk || leg.pattern < 0) continue;
                penalty[leg.pattern] *= 1.5;
                if (leg.line >= 0 && leg.line < static_cast<int>(line_patterns_.size())) {
                    for (int p : line_patterns_[leg.line]) penalty[p] *= 1.2;
                }
            }
        }
        RoutePlan alt = route_once(from, to, query, penalty);
        if (!alt.found) break;
        const std::string sig = signature_of(alt);
        if (std::find(signatures.begin(), signatures.end(), sig) != signatures.end())
            continue;
        signatures.push_back(sig);
        alts.push_back(std::move(alt));
    }

    std::stable_sort(alts.begin(), alts.end(), [&](const RoutePlan& a, const RoutePlan& b) {
        return metric_less(metric_of(a, query.mode), metric_of(b, query.mode), query.mode);
    });
    for (auto& a : alts) out.push_back(std::move(a));
    return out;
}

RoutePlan Network::route(int from, int to, const RouteQuery& query) const {
    auto all = routes(from, to, query);
    if (all.empty()) {
        RoutePlan p;
        p.error = "Rota bulunamadı.";
        return p;
    }
    return all.front();
}

// ============================================================================
// Konumdan konuma rota (çok kaynaklı Dijkstra)
// ============================================================================
std::uint64_t Network::grid_key(double lat, double lon) const {
    const long long ix = static_cast<long long>(std::floor(lat / stop_grid_cell_));
    const long long iy = static_cast<long long>(std::floor(lon / stop_grid_cell_));
    return (static_cast<std::uint64_t>(static_cast<std::uint32_t>(ix)) << 32) |
           static_cast<std::uint32_t>(iy);
}

std::vector<std::pair<int, int>> Network::nearby_stops(const geo::GeoPoint& p,
                                                       int max_m, int limit) const {
    std::vector<std::pair<int, int>> out;
    if (max_m <= 0 || limit <= 0 || !valid_geo(p)) return out;
    const double lat_span = static_cast<double>(max_m) / 111320.0;
    const double coslat = std::max(0.2, std::cos(p.lat * 3.14159265358979323846 / 180.0));
    const double lon_span = static_cast<double>(max_m) / (111320.0 * coslat);
    const long long ix0 = static_cast<long long>(std::floor((p.lat - lat_span) / stop_grid_cell_));
    const long long ix1 = static_cast<long long>(std::floor((p.lat + lat_span) / stop_grid_cell_));
    const long long iy0 = static_cast<long long>(std::floor((p.lon - lon_span) / stop_grid_cell_));
    const long long iy1 = static_cast<long long>(std::floor((p.lon + lon_span) / stop_grid_cell_));
    for (long long ix = ix0; ix <= ix1; ++ix) {
        for (long long iy = iy0; iy <= iy1; ++iy) {
            auto it = stop_grid_.find((static_cast<std::uint64_t>(static_cast<std::uint32_t>(ix)) << 32) |
                                      static_cast<std::uint32_t>(iy));
            if (it == stop_grid_.end()) continue;
            for (int s : it->second) {
                if (!stop_routable(s)) continue;
                const Stop& st = stops[static_cast<std::size_t>(s)];
                const double d = earth_meters(p.lat, p.lon, st.point.lat, st.point.lon);
                if (d > static_cast<double>(max_m)) continue;
                // Düz çizgi × 1,30: sokak kıvrımı için kaba tahmin.
                out.push_back({s, static_cast<int>(std::llround(d * 1.30))});
            }
        }
    }
    std::sort(out.begin(), out.end(), [](const auto& a, const auto& b) {
        if (a.second != b.second) return a.second < b.second;
        return a.first < b.first;
    });
    out.erase(std::unique(out.begin(), out.end(), [](const auto& a, const auto& b) {
                  return a.first == b.first;
              }), out.end());
    if (static_cast<int>(out.size()) > limit) out.resize(static_cast<std::size_t>(limit));
    return out;
}

RoutePlan Network::route_points_once(const std::vector<std::pair<int, int>>& starts,
                                     const std::vector<std::pair<int, int>>& goals,
                                     const RouteQuery& query) const {
    RoutePlan fail;
    fail.found = false;
    fail.error = "Konumdan konuma rota bulunamadı.";
    if (!graph_ready_) {
        fail.error = "Tam ağ grafiği hazır değil.";
        return fail;
    }
    const int service_day = query.service_date.empty()
                                ? -1
                                : weekday_of_date(query.service_date);
    if (!query.service_date.empty() && service_day < 0) {
        fail.error = "Hizmet tarihi geçersiz; YYYY-MM-DD biçiminde verilmeli.";
        return fail;
    }
    if (service_day >= 0 && !service_calendar_available) {
        fail.error = "Servis takvimi yüklenemedi; tarihli konum rotası üretilemez.";
        return fail;
    }
    std::vector<char> day_ok(patterns.size(), 1);
    if (service_day >= 0) {
        for (std::size_t pi = 0; pi < patterns.size(); ++pi)
            day_ok[pi] = pattern_active_on_day(patterns[pi], service_day,
                                               query.service_date) ? 1 : 0;
    }
    auto active_stop = [&](int s) {
        if (!stop_routable(s)) return false;
        if (service_day < 0) return true;
        for (int p : stop_patterns_[static_cast<std::size_t>(s)])
            if (p >= 0 && p < static_cast<int>(day_ok.size()) && day_ok[p]) return true;
        return false;
    };

    std::vector<std::pair<int, int>> use_starts, use_goals;
    for (const auto& c : starts)
        if (active_stop(c.first)) use_starts.push_back(c);
    for (const auto& c : goals)
        if (active_stop(c.first)) use_goals.push_back(c);
    if (use_starts.empty())
        fail.error = "Başlangıç konumuna yürüme mesafesinde kullanılabilir durak yok.";
    if (use_goals.empty())
        fail.error = "Varış konumuna yürüme mesafesinde kullanılabilir durak yok.";
    if (use_starts.empty() || use_goals.empty()) return fail;

    const bool time_dependent = query.depart >= 0;
    const std::array<int, CCount> order = cost_order(query.mode);
    const int state_count = static_cast<int>(adj_.size());
    std::vector<CostVec> dist(state_count, inf_cost());
    std::vector<int> dist_clock(state_count, kInf);
    std::vector<int> parent_state(state_count, -1);
    std::vector<int> parent_edge(state_count, -1);
    std::vector<int> parent_wait(state_count, 0);
    std::vector<std::uint8_t> parent_wait_flags(state_count, 0);
    std::vector<int> origin_state(state_count, -1);

    std::priority_queue<Label, std::vector<Label>, LabelCmp> pq(LabelCmp{order});
    for (const auto& c : use_starts) {
        const int s = c.first;
        const int wsec = static_cast<int>(std::llround(static_cast<double>(c.second) / kWalkMps));
        CostVec sc{};
        sc.fill(0);
        sc[CTime] = wsec;
        sc[CWalk] = c.second;
        sc[CUncertainty] = 1;   // düz çizgi tahmini
        const int clock = time_dependent ? query.depart * 60 + wsec : wsec;
        const int seed = hub_fresh_[static_cast<std::size_t>(s)];
        if (cost_better(sc, dist[static_cast<std::size_t>(seed)], order) ||
            (cost_equal(sc, dist[static_cast<std::size_t>(seed)]) && clock < dist_clock[static_cast<std::size_t>(seed)])) {
            dist[static_cast<std::size_t>(seed)] = sc;
            dist_clock[static_cast<std::size_t>(seed)] = clock;
            origin_state[static_cast<std::size_t>(seed)] = seed;
            pq.push(Label{seed, sc, clock});
        }
    }

    CostVec best_cost = inf_cost();
    int best_goal = -1, best_clock = kInf, best_end_stop = -1;

    while (!pq.empty()) {
        Label lab = pq.top();
        pq.pop();
        if (!cost_equal(lab.cost, dist[static_cast<std::size_t>(lab.state)])) continue;
        if (lab.clock != dist_clock[static_cast<std::size_t>(lab.state)]) continue;
        if (best_goal >= 0 &&
            (cost_better(best_cost, lab.cost, order) ||
             (cost_equal(best_cost, lab.cost) && lab.clock >= best_clock)))
            break;

        for (const auto& g : use_goals) {
            const int gs = g.first;
            if (lab.state != hub_fresh_[static_cast<std::size_t>(gs)] &&
                lab.state != hub_ridden_[static_cast<std::size_t>(gs)]) continue;
            const int egress = static_cast<int>(std::llround(static_cast<double>(g.second) / kWalkMps));
            CostVec total = lab.cost;
            total[CTime] += egress;
            total[CWalk] += g.second;
            total[CUncertainty] += 1;
            if (cost_better(total, best_cost, order) ||
                (cost_equal(total, best_cost) && lab.clock + egress < best_clock)) {
                best_cost = total;
                best_goal = lab.state;
                best_clock = lab.clock + egress;
                best_end_stop = gs;
            }
        }

        for (int eid : adj_[static_cast<std::size_t>(lab.state)]) {
            const GEdge& e = edges_[static_cast<std::size_t>(eid)];
            if ((e.kind == 0 || e.kind == 1 || e.kind == 3) &&
                !line_allowed(e.line, query.mode_mask)) continue;
            if ((e.kind == 0 || e.kind == 1) && service_day >= 0 &&
                (e.pattern < 0 || !day_ok[static_cast<std::size_t>(e.pattern)])) continue;
            if (e.kind == 4 && e.walk_m > query.max_walk_m) continue;

            CostVec nc = lab.cost;
            int nclock = lab.clock;
            int wait = 0;
            bool wknown = true, westimated = false, feasible = true;
            if (e.kind == 0 || e.kind == 1) {
                const Pattern& p = patterns[static_cast<std::size_t>(e.pattern)];
                if (!wait_seconds(p, e.pattern_index, lab.clock, time_dependent,
                                  service_day, wait, wknown, westimated, feasible)) continue;
                if (!feasible) continue;
                if (!wknown) {
                    nc[CUncertainty] += 2;
                    nc[CTime] += kUnknownWaitSec;
                } else if (westimated) {
                    nc[CUncertainty] += 1;
                }
                if (e.kind == 1) {
                    wait += kMinTransferSec;
                    westimated = true;
                    nc[CTransfers] += 1;
                }
                nc[CTime] += wait;
                nclock += wait;
            } else if (e.kind == 3) {
                const int actual = e.travel_sec >= 0 ? e.travel_sec : kUnknownTravelSec;
                nc[CTime] += actual;
                nclock += actual;
                nc[CRides] += 1;
                nc[CStops] += 1;
                if (!e.time_known) nc[CUncertainty] += 2;
                else if (e.time_estimated) nc[CUncertainty] += 1;
            } else if (e.kind == 4) {
                const int actual = e.travel_sec >= 0 ? e.travel_sec : kUnknownTravelSec;
                nc[CTime] += actual;
                nclock += actual;
                nc[CWalk] += e.walk_m;
                nc[CStops] += 1;
                if (!e.time_known) nc[CUncertainty] += 2;
                else if (e.time_estimated) nc[CUncertainty] += 1;
                if (e.confidence == TransferConfidence::CuratedMapping) nc[CUncertainty] += 1;
                else if (e.confidence == TransferConfidence::Unknown) nc[CUncertainty] += 2;
            }
            const bool better = cost_better(nc, dist[static_cast<std::size_t>(e.to)], order) ||
                                (cost_equal(nc, dist[static_cast<std::size_t>(e.to)]) &&
                                 nclock < dist_clock[static_cast<std::size_t>(e.to)]);
            if (better) {
                dist[static_cast<std::size_t>(e.to)] = nc;
                dist_clock[static_cast<std::size_t>(e.to)] = nclock;
                parent_state[static_cast<std::size_t>(e.to)] = lab.state;
                parent_edge[static_cast<std::size_t>(e.to)] = eid;
                parent_wait[static_cast<std::size_t>(e.to)] = wait;
                parent_wait_flags[static_cast<std::size_t>(e.to)] =
                    static_cast<std::uint8_t>((wknown ? 1u : 0u) | (westimated ? 2u : 0u));
                origin_state[static_cast<std::size_t>(e.to)] =
                    origin_state[static_cast<std::size_t>(lab.state)];
                pq.push(Label{e.to, nc, nclock});
            }
        }
    }

    if (best_goal < 0) {
        fail.error = "Seçili modlar ve aktarma kayıtlarıyla konumdan konuma rota bulunamadı.";
        return fail;
    }
    const int start_state_used = origin_state[static_cast<std::size_t>(best_goal)];
    int start_stop = -1;
    for (const auto& c : use_starts)
        if (hub_fresh_[static_cast<std::size_t>(c.first)] == start_state_used) { start_stop = c.first; break; }
    int start_walk = 0, start_sec = 0, end_walk = 0, end_sec = 0;
    for (const auto& c : use_starts)
        if (c.first == start_stop) { start_walk = c.second; break; }
    for (const auto& c : use_goals)
        if (c.first == best_end_stop) { end_walk = c.second; break; }
    start_sec = static_cast<int>(std::llround(static_cast<double>(start_walk) / kWalkMps));
    end_sec = static_cast<int>(std::llround(static_cast<double>(end_walk) / kWalkMps));
    if (start_stop < 0) {
        fail.error = "Yürüme bağlantısı çözülemedi.";
        return fail;
    }

    RoutePlan plan = reconstruct(start_state_used, best_goal, parent_state, parent_edge,
                                 parent_wait, parent_wait_flags);
    if (!plan.found) return fail;

    RouteLegPlan pre;
    pre.walk = true;
    pre.from_stop = -1;
    pre.to_stop = start_stop;
    pre.from_name = "Başlangıç konumu";
    pre.to_name = stops[static_cast<std::size_t>(start_stop)].name;
    pre.from_is_point = true;
    pre.walk_m = start_walk;
    pre.travel_sec = start_sec;
    pre.time_known = true;
    pre.time_estimated = true;
    pre.note = "Tahmini yürüme: düz çizgi × 1,30; gerçek yaya yolu ve erişim doğrulanmadı.";

    RouteLegPlan post;
    post.walk = true;
    post.from_stop = best_end_stop;
    post.to_stop = -1;
    post.from_name = stops[static_cast<std::size_t>(best_end_stop)].name;
    post.to_name = "Varış konumu";
    post.to_is_point = true;
    post.walk_m = end_walk;
    post.travel_sec = end_sec;
    post.time_known = true;
    post.time_estimated = true;
    post.note = "Tahmini yürüme: düz çizgi × 1,30; gerçek yaya yolu ve erişim doğrulanmadı.";

    plan.legs.insert(plan.legs.begin(), pre);
    plan.legs.push_back(post);
    plan.walk_m += start_walk + end_walk;
    plan.time_sec += start_sec + end_sec;
    plan.time_estimated = true;
    plan.service_point_visits += 2;
    plan.start_stop = start_stop;
    plan.end_stop = best_end_stop;
    plan.access_walk_m = start_walk;
    plan.egress_walk_m = end_walk;
    plan.access_walk_sec = start_sec;
    plan.egress_walk_sec = end_sec;
    plan.note = "Yürüme bağlantıları düz çizgi tahminidir; gerçek yaya rotası değil. " + plan.note;
    return plan;
}

std::vector<RoutePlan> Network::routes_from_candidates(
    const std::vector<std::pair<int, int>>& starts,
    const std::vector<std::pair<int, int>>& goals,
    const RouteQuery& query) const {
    std::vector<RoutePlan> out;
    if (query.mode == QueryMode::Accessible) {
        RoutePlan p;
        p.error = accessibility_available
                      ? "Erişilebilir rota henüz etkin değil."
                      : "Erişilebilirlik verisi yok; bu mod güvenilir biçimde desteklenmiyor.";
        out.push_back(p);
        return out;
    }
    if (query.mode == QueryMode::Balanced || query.mode == QueryMode::Comfort ||
        query.mode == QueryMode::FewestStops) {
        RoutePlan p;
        p.error = "Bu rota modu tam ağ profilinde desteklenmiyor.";
        out.push_back(p);
        return out;
    }
    out.push_back(route_points_once(starts, goals, query));
    return out;
}

std::vector<RoutePlan> Network::routes_points(const geo::GeoPoint& from,
                                              const geo::GeoPoint& to,
                                              const RouteQuery& query,
                                              int max_walk_m, int candidates) const {
    std::vector<RoutePlan> out;
    if (!valid_geo(from) || !valid_geo(to)) {
        RoutePlan p;
        p.error = "Başlangıç veya varış koordinatı geçersiz.";
        out.push_back(p);
        return out;
    }
    const auto starts = nearby_stops(from, max_walk_m, candidates);
    const auto goals = nearby_stops(to, max_walk_m, candidates);
    if (starts.empty() || goals.empty()) {
        RoutePlan p;
        p.error = starts.empty()
                      ? "Başlangıç konumuna " + std::to_string(max_walk_m) +
                            " m içinde rotalanabilir durak bulunamadı."
                      : "Varış konumuna " + std::to_string(max_walk_m) +
                            " m içinde rotalanabilir durak bulunamadı.";
        out.push_back(p);
        return out;
    }
    out = routes_from_candidates(starts, goals, query);
    for (auto& p : out) {
        if (!p.found) continue;
        p.has_start_point = true;
        p.start_point = from;
        p.has_end_point = true;
        p.end_point = to;
    }
    return out;
}

} // namespace rotaist::transit
