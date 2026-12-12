// ============================================================================
// RotaİST — app/route_api.hpp
// Tek GUI'nin iki veri sağlayıcısı arasındaki ortak sözleşme.
//
// DemoRouteProvider  : mevcut 46 duraklı akademik Network + Planner + Search
// TransitRouteProvider: gerçek M1B / Marmaray / M4 MVP TransitGraph
//
// GUI yalnızca bu arayüzü ve RouteResult/MapOverlay modelini tüketir. Bir
// sağlayıcıda bulunmayan özellik (süre, düzenleme, alternatif) null/boş kalır;
// yanlış bilgi üretilmez.
// ============================================================================
#pragma once
#include "../core/types.hpp"
#include "../core/text.hpp"
#include "../model/model.hpp"
#include "../geo/mercator.hpp"
#include <string>
#include <vector>

namespace rotaist::app {

enum class Profile { Full, Real, Demo };

inline const char* profile_label(Profile p) {
    switch (p) {
        case Profile::Full: return "Tüm İstanbul";
        case Profile::Real: return "Gerçek ağ MVP";
        case Profile::Demo: return "Akademik demo ağı";
    }
    return "?";
}

inline const char* profile_scope(Profile p) {
    switch (p) {
        case Profile::Full:
            return "İstanbul geneli çok modlu ağ — kaynaklı hat/durak, aktarma listeleri bağımsız doğrulanmadı";
        case Profile::Real:
            return "M1B / Marmaray / M4 koridoru — doğrulanmış sınırlı kapsam";
        case Profile::Demo:
            return "46 durak / 9 hat — temsilî süreli akademik ağ";
    }
    return "?";
}

// ------------------------------------------------------------------ Arama
struct SearchHit {
    int place = -1;
    int score = 0;
    MatchKind kind = MatchKind::Substring;
    // false ise bu kayıt hiçbir hizmet deseninde yok: listede ayrıştırılır,
    // seçilirse rotalanamaz açıklaması gösterilir.
    bool routable = true;
};

struct PlaceInfo {
    int index = -1;
    std::string id;          // kalıcı kimlik / servis noktası kimliği
    std::string name;
    std::string line;        // birincil hat kodu
    std::string mode;        // metro / marmaray / ...
    std::string district;    // yoksa boş
    std::vector<std::string> lines;
    bool has_geo = false;
    bool routable = true;    // hizmet deseni var mı
    geo::GeoPoint geo{};
};

// ------------------------------------------------------------------ Geometri
// Bacağın çizilen geometrisinin kaynağı. "Official" kaynaklı demektir;
// bağımsız doğrulama veya kesin ray güzergâhı iddiası DEĞİLDİR.
enum class LegGeometry : std::uint8_t {
    Unknown = 0,
    Official,       // kaynaklı hat geometrisi (İETT/OSM; bağımsız doğrulanmadı)
    Gtfs2024,       // 2024 GTFS shape — tarihî
    StopPolyline,   // durak koordinatlarından polyline (gerçek ray/yol değil)
    Schematic,      // şematik (gerçek güzergâh değil)
    None            // geometri yok
};

inline const char* leg_geometry_label(LegGeometry g) {
    switch (g) {
        case LegGeometry::Official: return "kaynaklı geometri (bağımsız doğrulanmadı)";
        case LegGeometry::Gtfs2024: return "2024 GTFS geometrisi (tarihî)";
        case LegGeometry::StopPolyline: return "durak noktaları (ray/yol değil)";
        case LegGeometry::Schematic: return "şematik (gerçek güzergâh değil)";
        case LegGeometry::None: return "geometri yok";
        default: return "geometri türü belirtilmemiş";
    }
}

// ------------------------------------------------------------------ Harita
// geographic=true ise x=lat, y=lon; false ise şematik x/y.
struct MapPoint { double x = 0, y = 0; };

struct OverlayLeg {
    std::string line;
    std::string mode;
    std::string color;          // "#RRGGBB" kaynaklı hat rengi; yoksa boş
    bool transfer = false;
    bool walk = false;
    bool has_from_to = false;
    LegGeometry geometry = LegGeometry::Unknown;
    MapPoint from{}, to{};
    // Doğrulanmış geometri yoksa boş kalır (aktarma için düz çizgi uydurulmaz).
    std::vector<MapPoint> points;
    // Bacağın üzerindeki durakların gerçek koordinatları (biniş..iniş).
    // Kaynakta koordinat yoksa boş kalır; 22 bin durağın tamamı haritaya basılmaz.
    std::vector<MapPoint> stop_points;
};

struct MapOverlay {
    bool geographic = false;
    std::vector<MapPoint> route;          // fit bounds için tüm noktalar
    bool has_start = false, has_end = false;
    MapPoint start{}, end{};
    std::vector<MapPoint> transfers;
    std::vector<OverlayLeg> legs;
};

// ------------------------------------------------------------------ Rota
// Rota ucu: gerçek durak veya harita/adres konumu. Konum ucu sağlayıcıda
// yakındaki duraklara bağlanır; grafa sahte durak eklenmez.
struct RouteEndpoint {
    int place = -1;              // sağlayıcının yer indeksi
    bool has_point = false;      // gerçek koordinat (adres/kurum/harita noktası)
    double lat = 0.0, lon = 0.0;
    std::string label;           // kullanıcıya gösterilen ad
    std::string district;        // biliniyorsa (OSM idari sınırı)
    bool ready() const { return place >= 0 || has_point; }
    bool is_stop() const { return place >= 0 && !has_point; }
};

struct RouteLeg {
    bool transfer = false;
    bool walk = false;
    bool from_is_point = false, to_is_point = false;   // konumdan konuma yürüme
    std::string line;
    std::string mode;
    std::string color;                // "#RRGGBB" kaynaklı hat rengi
    LegGeometry geometry = LegGeometry::Unknown;
    int from = -1, to = -1;
    std::string from_name, to_name;
    std::vector<std::string> stops;   // biniş..iniş (ara istasyonlar dahil)
    int ride_segments = 0;
    bool time_known = false;
    bool time_estimated = false;
    double time_min = 0;
    // Aktarma/yürüme: yalnız veride kayıtlı mesafe varsa dolu. Yürüme süresi
    // düz mesafeden tahmin edilir; gerçek yaya rotası DEĞİLDİR.
    int walk_m = 0;
    bool walk_distance_known = false;
    std::string walk_source;          // ör. rail_transfers_xlsx
    std::string walk_verification;    // bağımsız doğrulanmadı / bilinmiyor
    std::string note;
};

struct RouteResult {
    bool found = false;
    Profile profile = Profile::Demo;
    std::string error;
    // Konumdan konuma rota uçları (gerçek durak uçlarında boş).
    std::string start_label, end_label;
    bool start_is_point = false, end_is_point = false;
    int access_walk_m = 0, egress_walk_m = 0;
    int transfers = 0;
    int ride_segments = 0;          // sürüş kenarı sayısı; durak sayısı DEĞİL
    int service_point_visits = 0;   // başlangıç + adım varışları
    int unique_named_stations = 0;  // ad eşitliğine göre yaklaşık
    bool time_known = false;
    bool time_estimated = false;    // süre kısmen/ tamamen tahmini
    std::string time_note;
    std::vector<RouteLeg> legs;
    MapOverlay overlay;
};

struct RouteOptions {
    QueryMode mode = QueryMode::Fast;
    int depart = -1;                 // -1 = statik; dakika
    Weights weights{1.0, 8.0, 6.0};  // demo ağı ağırlıkları
    int alternatives = 3;
    std::uint32_t mode_mask = kAllTransitModes;  // tam ağ mod filtresi
    int max_walk_m = 5000;                        // kaynaklı aktarma yürümesi
    // Konum ucundan durağa erişim yürümesi (düz çizgi tahmini). Daha uzun
    // mesafeler aday olarak kabul edilmez; gerçek yaya ağı yok.
    int max_access_walk_m = 1200;
    // Tam ağda hizmet günü ("YYYY-MM-DD"). Boş = gün bilinmiyor.
    std::string service_date;
};

inline std::string route_count_summary(const RouteResult& r) {
    if (!r.found) return "Rota yok";
    std::string s = std::to_string(r.ride_segments) + " sürüş segmenti";
    s += " · " + std::to_string(r.service_point_visits) + " servis noktası ziyareti";
    s += " · " + std::to_string(r.transfers) + " aktarma";
    if (r.unique_named_stations > 0)
        s += " · " + std::to_string(r.unique_named_stations) + " farklı ad (yaklaşık)";
    return s;
}

// ------------------------------------------------------------------ Sağlayıcı
class RouteProvider {
public:
    virtual ~RouteProvider() = default;

    virtual Profile profile() const = 0;
    virtual std::string title() const = 0;
    virtual std::string scope_note() const = 0;
    virtual std::string data_note() const = 0;
    virtual bool ready() const = 0;
    virtual std::string error() const = 0;

    virtual int place_count() const = 0;
    virtual PlaceInfo place(int index) const = 0;
    virtual std::vector<SearchHit> search(const std::string& query, std::size_t limit = 10) const = 0;
    virtual std::vector<RouteResult> routes(int from, int to, const RouteOptions& options) const = 0;

    // Konum/adres uçlarıyla rota. Varsayılan: yalnız iki gerçek durak.
    // FullRouteProvider bunu yakın durak adayları + çok kaynaklı Dijkstra ile
    // genişletir; diğer profiller açık hata döndürür (sessiz sahte rota yok).
    virtual std::vector<RouteResult> routes_endpoints(const RouteEndpoint& from,
                                                      const RouteEndpoint& to,
                                                      const RouteOptions& options) const {
        if (from.is_stop() && to.is_stop())
            return routes(from.place, to.place, options);
        RouteResult r;
        r.profile = profile();
        r.error = "Bu profilde adres/kurum konumundan konuma rota desteklenmiyor; "
                  "gerçek durak seçin veya Tüm İstanbul profilini kullanın.";
        return {r};
    }

    virtual bool supports_mode(QueryMode mode) const = 0;
    virtual bool supports_editing() const = 0;

    // Bu yerden toplu taşıma rotası başlatılabilir mi? Varsayılan: evet.
    // Hizmet deseni olmayan duraklar sağlayıcıda false döner.
    virtual bool routable_place(int) const { return true; }

    // Sağlayıcının veri kalitesi özeti (geometri/süre/aktarma sınıfları).
    // Veri kalitesi bilinmiyorsa boş kalır; uydurulmaz.
    virtual std::string quality_note() const { return {}; }

    // Tarih/saat desteğinin gerçek durumu: hangi takvim verisi var, hangi
    // hizmette tarihî tarife kullanılıyor ve neyin bilinmediği. Destek yoksa
    // boş kalır; arayüz bu metni görünür tutar.
    virtual std::string schedule_note() const { return {}; }
};

} // namespace rotaist::app
