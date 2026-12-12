// ============================================================================
// RotaİST — transit/network.hpp
// İstanbul geneli çok modlu ağ modeli ve yönlendirme çekirdeği.
//
// Bu modül, mevcut küçük TransitGraph MVP'sinden bağımsızdır. Veri modeli
// ayrı kavramları ayrı tutar:
//   Agency, PhysicalStation, Stop (platform), Line (route), Pattern (service
//   pattern + direction), Schedule, Trip/StopTime (ayrı, şu an boş),
//   Shape, RideEdge, WalkEdge/Transfer, Calendar, Fare, Accessibility.
//
// Yönlendirme durum grafiği:
//   HubFresh(stop)  : henüz sürüş yapılmadı; ilk biniş aktarma sayılmaz.
//   HubRidden(stop) : bir sürüşten inildi; sonraki biniş 1 aktarmadır.
//   Ride(pattern,i) : pattern'in i. durağındaki araç üzerindeki durum.
//
// Böylece son iniş aktarma olarak sayılmaz; aynı duraktan yeniden biniş ise
// aktarma sayılır. Yürüme kenarları HubFresh/HubRidden durumunu korur.
// ============================================================================
#pragma once
#include "../core/text.hpp"
#include "../core/types.hpp"
#include "../geo/mercator.hpp"
#include <array>
#include <cstdint>
#include <map>
#include <string>
#include <unordered_map>
#include <utility>
#include <vector>

namespace rotaist::transit {

// ------------------------------------------------------------------ Kalite
// JSON'daki tek bir "verified"/"shape_kind" alanına sıkışmış durumlar burada
// ayrı ayrı temsil edilir. Sınıflar yükleme sırasında kaynak alanlarından
// türetilir; veri dosyası değiştirilmez.
// DİKKAT: Bu enum gerçek dünya hizmet aktifliğini değil, yalnız durağın
// yüklenen servis desenleriyle ilişkisini sınıflandırır. Bir durağın hiçbir
// desende bulunmaması "hizmet dışı" olduğunu kanıtlamaz; yalnız bu veri
// paketinde rotalanamadığını gösterir.
enum class ServiceStatus : std::uint8_t {
    Unknown = 0,
    InServicePattern,   // en az bir servis deseninde geçiyor (aktiflik kanıtı DEĞİL)
    NoServicePattern,   // hiçbir servis desenine bağlı değil → rotalanamaz
};

// GeometryQuality yalnız "geometri nereden geldi" sorusunu yanıtlar.
// Official: kaynaklı İETT güzergâh dosyasıyla route_code üzerinden eşleşmiş
// geometri. Bu sınıf, geometrinin hataya karşı bağımsız doğrulandığını veya
// her durağın hat üzerinde olduğunu GARANTİ ETMEZ; yalnız kaynağı belirtir.
enum class GeometryQuality : std::uint8_t {
    None = 0,      // geometri yok
    Official,      // kaynaklı hat geometrisi (IETT resmî güzergâh; bağımsız doğrulanmadı)
    Gtfs2024,      // 2024 GTFS shape — tarihî, güncel olmayabilir
    StopPolyline,  // durak koordinatlarından üretilmiş polyline (gerçek ray/yol değil)
    Schematic,     // şematik station-to-station (gerçek güzergâh değil)
};

enum class TimeQuality : std::uint8_t {
    Unknown = 0,
    Official,          // kaynaklı tarife / durak süresi
    Gtfs2024Stale,     // 2024 GTFS — güncel değil
    Estimated,         // enterpolasyon / oransal dağıtım / sefer sayısı yok
    NoTrips,           // sefer ve süre bilgisi yok
};

// Kaynak kökeni (source_id) ile kaynak türü, doğrulama durumu ve rotada
// kullanılan güven ayrı kavramlardır. "Resmî veri setinde listelenmiş" bir
// çift, bağımsız olarak doğrulanmış demek değildir.
enum class TransferSourceType : std::uint8_t {
    Unknown = 0,
    OfficialDataset,
    Curated,
};

enum class TransferVerification : std::uint8_t {
    Unknown = 0,
    SourceListed,        // resmî veri setinde listelenmiş; çift bazında bağımsız doğrulama yok
    CuratedUnverified,   // isim + mesafe eşleştirmesi; bağımsız doğrulanmadı
};

enum class TransferConfidence : std::uint8_t {
    Unknown = 0,
    OfficialDataset,   // resmî aktarma listesi (rail_transfers_xlsx) — bağımsız doğrulanmadı
    CuratedMapping,    // isim + mesafe eşleştirmesiyle küratörlü — bağımsız doğrulanmadı
};

// Hat verisinin geçerlilik penceresi ile anlık görüntü tarihi karşılaştırması.
// CurrentWindow "hizmet aktif" demek değildir; yalnız pencerenin anlık
// görüntüyü kapsadığını söyler.
enum class FreshnessStatus : std::uint8_t {
    Unknown = 0,
    CurrentWindow,
    Stale,
    Future,
};

inline const char* service_status_label(ServiceStatus s) {
    switch (s) {
        case ServiceStatus::InServicePattern: return "servis desenine bağlı";
        case ServiceStatus::NoServicePattern: return "servis deseni yok";
        default: return "ilişki bilinmiyor";
    }
}

inline const char* freshness_status_label(FreshnessStatus f) {
    switch (f) {
        case FreshnessStatus::CurrentWindow:
            return "geçerlilik penceresi anlık görüntüyü kapsıyor (aktiflik doğrulanmadı)";
        case FreshnessStatus::Stale: return "geçerlilik penceresi geçmişte (eski anlık görüntü)";
        case FreshnessStatus::Future: return "geçerlilik penceresi henüz başlamamış";
        default: return "geçerlilik penceresi bilinmiyor";
    }
}

inline const char* geometry_quality_label(GeometryQuality g) {
    switch (g) {
        case GeometryQuality::Official: return "kaynaklı hat geometrisi";
        case GeometryQuality::Gtfs2024: return "2024 GTFS shape (tarihî)";
        case GeometryQuality::StopPolyline: return "durak noktaları (ray/yol değil)";
        case GeometryQuality::Schematic: return "şematik (gerçek güzergâh değil)";
        default: return "geometri yok";
    }
}

inline const char* time_quality_label(TimeQuality t) {
    switch (t) {
        case TimeQuality::Official: return "kaynaklı tarife";
        case TimeQuality::Gtfs2024Stale: return "2024 GTFS (güncel değil)";
        case TimeQuality::Estimated: return "tahmini süre";
        case TimeQuality::NoTrips: return "sefer/süre bilgisi yok";
        default: return "süre kalitesi bilinmiyor";
    }
}

// Test ve raporlama için salt-okunur sınıflandırıcılar. Kayıt üretmezler.
TransferSourceType classify_transfer_source(const std::string& source_id);
TransferVerification classify_transfer_verification(const std::string& source_id);
TransferConfidence classify_transfer_confidence(const std::string& source_id);
FreshnessStatus classify_freshness(const std::string& effective_date,
                                  const std::string& snapshot_at,
                                  const std::string& source_id = "");

inline const char* transfer_source_type_label(TransferSourceType t) {
    switch (t) {
        case TransferSourceType::OfficialDataset: return "resmî veri seti";
        case TransferSourceType::Curated: return "küratörlü eşleştirme";
        default: return "kaynak türü bilinmiyor";
    }
}

inline const char* transfer_verification_label(TransferVerification v) {
    switch (v) {
        case TransferVerification::SourceListed:
            return "resmî veri setinde listelenmiş (bağımsız doğrulanmadı)";
        case TransferVerification::CuratedUnverified:
            return "küratörlü eşleştirme (bağımsız doğrulanmadı)";
        default: return "doğrulama durumu bilinmiyor";
    }
}

inline const char* transfer_confidence_label(TransferConfidence c) {
    switch (c) {
        case TransferConfidence::OfficialDataset:
            return "resmî aktarma listesi (bağımsız doğrulanmadı)";
        case TransferConfidence::CuratedMapping:
            return "küratörlü eşleştirme (bağımsız doğrulanmadı)";
        default: return "kaynağı doğrulanmamış aktarma";
    }
}

// ------------------------------------------------------------------ Kaynak
struct Agency {
    std::string id;
    std::string name;
    std::string url;
    std::string license;
};

// Fiziksel istasyon ile durak/platform ayrı tutulur. Kaynak veri setinde
// güvenilir istasyon eşlemesi olmadığı için şu an 1:1'dir; aynı adlı farklı
// duraklar birleştirilmez.
struct PhysicalStation {
    std::string id;
    std::string name;
    geo::GeoPoint point{};
};

struct Stop {
    std::string id;
    std::string name;
    std::string station_id;
    std::string code;
    std::string district;
    geo::GeoPoint point{};
    std::vector<std::string> modes;
    std::vector<int> lines;              // hat indeksleri
    bool accessible = false;
    bool accessible_known = false;
    std::string source_id;
    std::string source_url;
    ServiceStatus service_status = ServiceStatus::Unknown;
};

struct Line {
    std::string id;
    std::string code;
    std::string name;
    std::string mode;
    std::string agency;
    std::string color;
    std::string source_id;
    std::string source_url;
    std::string effective_date;
    std::string geometry_kind;
    std::string time_basis;
    FreshnessStatus freshness = FreshnessStatus::Unknown;
    int route_type = 0;
    int headway_sec = 0;
    int travel_time_sec = 0;
};

struct Schedule {
    int pattern = -1;
    int first_dep = -1;      // gün başından itibaren saniye
    int last_dep = -1;
    int headway_sec = 0;
    std::string basis;
    bool time_known = false;
    bool time_estimated = false;
};

struct Pattern {
    std::string id;
    std::string direction;
    std::string headsign;
    std::string shape_kind;
    std::string source_id;
    std::string time_basis;
    int line = -1;
    std::vector<int> stops;
    std::vector<int> edge_sec;       // stops.size()-1; bilinmiyorsa -1
    std::vector<int> cum_sec;        // stops.size(); bilinmiyorsa -1
    std::vector<geo::GeoPoint> shape;
    int trips = 0;
    int first_dep = -1;
    int last_dep = -1;
    int headway_sec = 0;
    bool time_known = false;
    bool time_estimated = false;
    GeometryQuality geometry_quality = GeometryQuality::None;
    TimeQuality time_quality = TimeQuality::Unknown;

    // ---- GTFS servis kimliği (yalnız İETT GTFS desenlerinde) -------------
    // Bu alanlar JSON'dan okunur ve GÜN BAZLI bekleme/servis kararında
    // kullanılır. service_id -> gün eşlemesi data/network/manifest.json
    // içindeki service_calendar'dan yüklenir; network.json'da gün bilgisi yok.
    std::vector<std::string> service_ids;
    std::map<std::string, int> trips_by_service;
    std::map<std::string, int> headway_by_service;
    std::string headway_basis;
    std::string service_start;       // YYYY-MM-DD (desenin servislerinin birleşimi)
    std::string service_end;
    bool service_valid = true;       // JSON: en az bir servis tarih aralığında
    bool service_info_known = false; // service_id + takvim eşlemesi yüklendi
    // 0 = Pazartesi ... 6 = Pazar
    std::array<bool, 7> service_days{{false, false, false, false, false, false, false}};
    std::array<int, 7> headway_by_day{{0, 0, 0, 0, 0, 0, 0}};
    // Referans tarihte fiilen çalışan servisin geçerli olduğu günler. Tarife
    // saatleri (first_dep/last_dep) yalnız bu günler için kesin kabul edilir.
    std::array<bool, 7> reference_service_days{{false, false, false, false, false, false, false}};
};

struct Transfer {
    int from = -1;
    int to = -1;
    int walk_m = 0;
    int duration_sec = 0;
    std::string kind;
    std::string note;
    std::string source_id;
    std::string source_url;
    // JSON'daki verified alanı v2'de "rotada kullanılıyor" anlamına gelir;
    // resmî/küratörlü ayrımı confidence alanındadır.
    bool verified = false;
    TransferSourceType source_type = TransferSourceType::Unknown;
    TransferVerification verification = TransferVerification::Unknown;
    TransferConfidence confidence = TransferConfidence::Unknown;
};

// Ayrı model nesneleri. Kaynaklı tam sefer/stop_time/fare/takvim verisi
// yüklenene kadar boş kalır; uydurulmaz.
struct Trip {
    std::string id;
    int pattern = -1;
    int start_sec = -1;
    std::string service_id;
};

struct StopTime {
    int trip = -1;
    int stop = -1;
    int arrival_sec = -1;
    int departure_sec = -1;
    int sequence = 0;
};

struct Calendar {
    std::string service_id;
    bool monday = false, tuesday = false, wednesday = false, thursday = false;
    bool friday = false, saturday = false, sunday = false;
    std::string start_date, end_date;
};

struct Fare {
    std::string id;
    std::string name;
    double amount = 0.0;
    std::string currency;
    std::string note;
};

struct RideEdge {
    int pattern = -1;
    int from_index = -1;
    int to_index = -1;
    int from_stop = -1;
    int to_stop = -1;
    int travel_sec = -1;
    bool time_known = false;
    bool time_estimated = false;
};

struct WalkEdge {
    int from_stop = -1;
    int to_stop = -1;
    int walk_m = 0;
    int duration_sec = 0;
    std::string kind;
    std::string note;
    std::string source_id;
};

// ------------------------------------------------------------------ Rota
struct RouteQuery {
    QueryMode mode = QueryMode::Fast;
    int depart = -1;                 // dakika; -1 = statik
    std::uint32_t mode_mask = kAllTransitModes;
    int max_walk_m = 5000;
    int alternatives = 3;
    // Hizmet tarihi "YYYY-MM-DD". Boş = gün bilinmiyor (mevcut davranış).
    // Dolu ise yalnız o gün gerçekten çalıştığı kanıtlanan servis desenleri
    // kullanılır; takvimi bilinmeyen desen "o gün aktif" sayılmaz.
    std::string service_date;
};

struct RouteLegPlan {
    bool transfer = false;
    bool walk = false;
    TransferConfidence transfer_confidence = TransferConfidence::Unknown;
    int line = -1;
    int pattern = -1;
    int from_stop = -1;
    int to_stop = -1;
    int from_index = -1;
    int to_index = -1;
    int ride_segments = 0;
    int wait_sec = 0;
    int travel_sec = 0;
    int walk_m = 0;
    // Yeniden binişte bekleme içine katılan asgari araç değiştirme süresi.
    // 0 = ilk biniş / aktarma değil.
    int transfer_overhead_sec = 0;
    bool time_known = true;
    bool time_estimated = false;
    std::vector<int> stops;
    std::string note;
    // Konumdan konuma rotada ilk/son yürüme bacağının etiketi (durak adı
    // yerine "Başlangıç konumu" gibi). Gerçek durak uçlarında boştur.
    std::string from_name, to_name;
    bool from_is_point = false, to_is_point = false;
};

struct StopSearchHit {
    int stop = -1;
    int score = 0;
    MatchKind kind = MatchKind::Substring;
    bool routable = true;    // bir servis desenine bağlı mı (aramada öncelik)
};

struct RoutePlan {
    bool found = false;
    std::string error;
    int transfers = 0;
    int ride_segments = 0;
    int service_point_visits = 0;
    int unique_named_stations = 0;
    int walk_m = 0;
    int time_sec = 0;
    bool time_known = true;
    bool time_estimated = false;
    std::vector<RouteLegPlan> legs;
    std::string note;
    // Konumdan konuma rota: gerçek başlangıç/varış koordinatları ve biniş/inme
    // durakları. Düz çizgi yürüme bağlantısı ayrı ve tahmini olarak işaretlenir.
    bool has_start_point = false, has_end_point = false;
    geo::GeoPoint start_point{}, end_point{};
    int start_stop = -1, end_stop = -1;
    int access_walk_m = 0, egress_walk_m = 0;
    int access_walk_sec = 0, egress_walk_sec = 0;
};

// "YYYY-MM-DD" → 0 = Pazartesi ... 6 = Pazar; geçersizse -1.
int weekday_of_date(const std::string& iso_date);

class Network {
public:
    // ---------------------------------------------------------------- Veri
    std::string schema;
    std::string generated_at;
    std::string attribution;
    std::string license;
    std::vector<Agency> agencies;
    std::vector<PhysicalStation> physical_stations;
    std::vector<Stop> stops;
    std::vector<Line> lines;
    std::vector<Pattern> patterns;
    std::vector<Schedule> schedules;
    std::vector<Transfer> transfers;
    std::vector<RideEdge> ride_edges;
    std::vector<WalkEdge> walk_edges;
    std::vector<Trip> trips;
    std::vector<StopTime> stop_times;
    std::vector<Calendar> calendars;
    std::vector<Fare> fares;
    std::vector<std::string> limitations;
    std::map<std::string, int> lines_by_mode;
    std::map<std::string, int> stops_by_mode;
    int candidate_transfers_not_used = 0;
    bool accessibility_available = false;
    // manifest.json'daki service_calendar yüklendi mi? Tarihli rota yalnız
    // bu veri varsa üretilir; yoksa günü bilinmeyen servis aktif sayılmaz.
    bool service_calendar_available = false;

    static Network load(const std::string& path, std::string* error = nullptr);

    bool ready() const { return !stops.empty() && !lines.empty() && !patterns.empty(); }
    // Adı bilinçli olarak "routable": yalnız servis desenine bağlılığı söyler,
    // gerçek hizmet aktifliğini iddia etmez.
    bool stop_routable(int stop) const {
        return stop >= 0 && stop < static_cast<int>(stops.size()) &&
               stops[stop].service_status == ServiceStatus::InServicePattern;
    }
    // Aynı hat/yön/durak dizisini paylaşan desen (sefer varyantı). Silinmez;
    // alternatif rotada aynı güzergâhın tekrar sunulmasını engellemek için
    // kullanılır.
    bool pattern_same_stop_sequence(int pattern) const {
        return pattern >= 0 && pattern < static_cast<int>(pattern_same_stops_.size()) &&
               pattern_same_stops_[pattern] != 0;
    }
    int duplicate_stop_sequence_groups() const { return duplicate_stop_groups_; }
    int find_stop(const std::string& id) const;
    // Tarihli sorguda bu desen gerçekten çalışıyor mu? service_id günü,
    // servis tarih aralığı ve o günkü sefer sayısı birlikte denetlenir.
    bool pattern_active_on_date(int pattern, const std::string& iso_date) const;
    // 0..6 (Pzt..Paz) için gün bazlı sıklık; -1 = gün bilinmiyor (referans sıklık).
    int pattern_headway_on_day(int pattern, int day) const;
    int pattern_trips_on_day(int pattern, int day) const;
    // Yönlendirmenin kullandığı bekleme modelinin tanılama arayüzü. Depart
    // verilmiş gibi hesaplar; tarife penceresi dışında false (uygun sefer yok).
    bool pattern_wait_seconds(int pattern, int index, int depart_min,
                              const std::string& service_date, int& wait,
                              bool& known, bool& estimated) const;
    std::vector<int> lines_at_stop(int stop) const;
    std::vector<int> stops_on_line(int line) const;
    std::vector<StopSearchHit> search(const std::string& query, std::size_t limit = 10) const;

    // İlk rota en iyi (seçilen moda göre); sonrakiler cezalı ağırlıkla üretilen
    // gerçek alternatiflerdir. K-en kısa yol iddiası yoktur.
    std::vector<RoutePlan> routes(int from, int to, const RouteQuery& query) const;
    RoutePlan route(int from, int to, const RouteQuery& query) const;

    // Konumdan konuma rota: gerçek koordinat uçları için yakındaki
    // rotalanabilir duraklar değerlendirilir ve çok kaynaklı Dijkstra bir kez
    // çalıştırılır. Ana graf kopyalanmaz veya değiştirilmez. Yürüme bağlantısı
    // düz çizgi tahminidir; gerçek yaya yolu değildir.
    std::vector<RoutePlan> routes_points(const geo::GeoPoint& from,
                                         const geo::GeoPoint& to,
                                         const RouteQuery& query,
                                         int max_walk_m = 1200,
                                         int candidates = 6) const;

    // Bir koordinatın max_m yarıçapındaki rotalanabilir durakları; (durak,
    // yürüme metresi) çiftleri, en yakın önce. Uzamsal ızgara kullanılır.
    std::vector<std::pair<int, int>> nearby_stops(const geo::GeoPoint& p,
                                                  int max_m, int limit) const;

    // Sağlayıcı ön filtre uyguladıktan sonra (ör. su geçişi koruması) hazır
    // aday listeleriyle tek çok kaynaklı Dijkstra çalıştırır.
    std::vector<RoutePlan> routes_from_candidates(
        const std::vector<std::pair<int, int>>& starts,
        const std::vector<std::pair<int, int>>& goals,
        const RouteQuery& query) const;

    bool line_allowed(int line, std::uint32_t mask) const;
    std::uint32_t line_mode_bit(int line) const;

private:
    // ---------------------------------------------------------------- İndeks
    std::vector<std::string> name_norm_;
    std::vector<std::string> name_joined_;
    std::vector<std::vector<std::string>> name_tokens_;
    std::vector<std::vector<int>> stop_lines_;
    std::vector<std::vector<int>> stop_patterns_;
    std::vector<std::vector<int>> line_patterns_;
    std::vector<char> pattern_same_stops_;
    int duplicate_stop_groups_ = 0;

    // manifest.json service_calendar: service_id -> gün aralığı ve hafta günleri.
    struct CalendarSpec {
        std::string name;
        std::string start;   // YYYY-MM-DD
        std::string end;     // YYYY-MM-DD
        std::array<bool, 7> days{{false, false, false, false, false, false, false}};
        bool active_on_reference = false;
    };
    std::map<std::string, CalendarSpec> service_calendar_;
    bool load_service_calendar(const std::string& network_path);
    bool pattern_active_on_day(const Pattern& p, int day, const std::string& iso_date) const;

    // ---------------------------------------------------------------- Graf
    struct GEdge {
        int to = -1;
        std::uint8_t kind = 0;       // 0 board-fresh, 1 board-ridden, 2 alight, 3 ride, 4 walk
        int line = -1;
        int pattern = -1;
        int pattern_index = -1;
        int travel_sec = -1;
        int walk_m = 0;
        bool time_known = false;
        bool time_estimated = false;
        TransferConfidence confidence = TransferConfidence::Unknown;
    };

    std::vector<GEdge> edges_;
    std::vector<std::vector<int>> adj_;
    std::vector<int> hub_fresh_;
    std::vector<int> hub_ridden_;
    std::vector<std::vector<int>> ride_state_;
    bool graph_ready_ = false;

    // Durak uzamsal ızgarası (yakın durak adayları için).
    std::unordered_map<std::uint64_t, std::vector<int>> stop_grid_;
    double stop_grid_cell_ = 0.01;   // ~1,1 km
    std::uint64_t grid_key(double lat, double lon) const;

    RoutePlan route_points_once(const std::vector<std::pair<int, int>>& starts,
                                const std::vector<std::pair<int, int>>& goals,
                                const RouteQuery& query) const;

    void build_indices();
    void build_graph();
    RoutePlan route_once(int from, int to, const RouteQuery& query,
                         const std::vector<double>& pattern_penalty) const;
    RoutePlan reconstruct(int start_state, int goal_state,
                          const std::vector<int>& parent_state,
                          const std::vector<int>& parent_edge,
                          const std::vector<int>& parent_wait,
                          const std::vector<std::uint8_t>& parent_wait_flags) const;

    bool wait_seconds(const Pattern& pattern, int index, int current_time,
                      bool time_dependent, int service_day,
                      int& wait, bool& known, bool& estimated,
                      bool& feasible) const;
    int pattern_travel_sec(const Pattern& pattern, int index) const;
    bool pattern_estimated(const Pattern& pattern) const;
};

} // namespace rotaist::transit
