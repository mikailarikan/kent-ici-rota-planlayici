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

enum class Profile { Real, Demo };

inline const char* profile_label(Profile p) {
    return p == Profile::Real ? "Gerçek ağ MVP" : "Akademik demo ağı";
}

inline const char* profile_scope(Profile p) {
    return p == Profile::Real
               ? "M1B / Marmaray / M4 koridoru — doğrulanmış sınırlı kapsam"
               : "46 durak / 9 hat — temsilî süreli akademik ağ";
}

// ------------------------------------------------------------------ Arama
struct SearchHit {
    int place = -1;
    int score = 0;
    MatchKind kind = MatchKind::Substring;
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
    geo::GeoPoint geo{};
};

// ------------------------------------------------------------------ Harita
// geographic=true ise x=lat, y=lon; false ise şematik x/y.
struct MapPoint { double x = 0, y = 0; };

struct OverlayLeg {
    std::string line;
    std::string mode;
    bool transfer = false;
    bool has_from_to = false;
    MapPoint from{}, to{};
    // Doğrulanmış geometri yoksa boş kalır (aktarma için düz çizgi uydurulmaz).
    std::vector<MapPoint> points;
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
struct RouteLeg {
    bool transfer = false;
    std::string line;
    std::string mode;
    int from = -1, to = -1;
    std::string from_name, to_name;
    std::vector<std::string> stops;   // biniş..iniş (ara istasyonlar dahil)
    int ride_segments = 0;
    bool time_known = false;
    double time_min = 0;
    std::string note;
};

struct RouteResult {
    bool found = false;
    Profile profile = Profile::Demo;
    std::string error;
    int transfers = 0;
    int ride_segments = 0;          // sürüş kenarı sayısı; durak sayısı DEĞİL
    int service_point_visits = 0;   // başlangıç + adım varışları
    int unique_named_stations = 0;  // ad eşitliğine göre yaklaşık
    bool time_known = false;
    std::string time_note;
    std::vector<RouteLeg> legs;
    MapOverlay overlay;
};

struct RouteOptions {
    QueryMode mode = QueryMode::Fast;
    int depart = -1;                 // -1 = statik
    Weights weights{1.0, 8.0, 6.0};  // demo ağı ağırlıkları
    int alternatives = 3;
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

    virtual bool supports_mode(QueryMode mode) const = 0;
    virtual bool supports_editing() const = 0;
};

} // namespace rotaist::app
