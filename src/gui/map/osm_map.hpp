// ============================================================================
// RotaİST — gui/map/osm_map.hpp
// OSM raster haritası + görünür alana kırpılmış durak katmanı + ortak
// RouteResult overlay'i. Demo ve gerçek/tam profiller aynı MapOverlay modelini
// tüketir; aktarma için düz çizgi veya yürüme geometrisi uydurulmaz.
//
// PERFORMANS:
//  * 22.737 durak her karede çizilmez; StopLayer yalnız görünür bölgeyi seçer.
//  * Zoom < 13.5 ve 500+ görünür durakta marker'lar ekran ızgarasında
//    kümelenir; küme sayısı yazılmaz, büyük daire çizilmez.
//  * Seçili başlangıç/varış ve hover'lı durak her zaman öncelikli çizilir.
// ============================================================================
#pragma once
#include "tile_manager.hpp"
#include "stop_layer.hpp"
#include "../../app/route_api.hpp"
#include <SFML/Graphics.hpp>
#include <string>
#include <vector>

namespace rotaist::gui {

struct OsmStation {
    int index = -1;              // aktif sağlayıcıdaki yer indeksi
    std::string id;
    std::string name;
    std::string line;
    geo::Point world{};
};

struct OsmLine {
    std::string id;
    std::string mode;
    std::vector<geo::Point> points;
};

struct OsmDrawStats {
    std::size_t total_stops = 0;     // katmandaki toplam marker
    std::size_t visible_stops = 0;   // görünür alandaki kayıt (tür/zoom filtresinden önce)
    std::size_t filtered_stops = 0;  // tür/zoom filtresinden geçen
    std::size_t drawn_markers = 0;   // çizilen marker/küme sayısı
    std::size_t clusters = 0;        // küme sayısı (1'li kümeler dahil)
    bool clustered = false;
};

class OsmMap {
public:
    OsmMap(TileConfig config, const sf::Font& font);

    void set_rect(float x, float y, float w, float h);
    void reset();
    void center_on(double lat, double lon, double zoom);

    void set_network(std::vector<OsmStation> stations, std::vector<OsmLine> lines);
    // Tam ağ için hafif marker katmanı (isim kopyası yok).
    void set_stop_markers(std::vector<StopMarker> markers);
    void clear_stop_markers();
    void set_selected_stops(int origin, int dest);
    // Haritada seçilen koordinat (adres/kurum/harita noktası).
    void set_selected_point(bool has, double lat, double lon, const std::string& label);

    // Ulaşım türü katmanları: kapalı türün durakları ne çizilir ne tıklanır.
    void set_mode_mask(std::uint32_t mask) { mode_mask_ = mask; }
    std::uint32_t mode_mask() const { return mode_mask_; }
    // Tek bir noktaya odaklan (adres/kurum araması sonrası).
    void focus_point(double lat, double lon, double zoom = 15.5);

    void set_overlay(const app::MapOverlay& ov);
    void clear_overlay();
    bool fit_overlay();
    void focus_leg(int overlay_leg);
    void set_selected_leg(int overlay_leg) { selected_leg_ = overlay_leg; }
    int selected_leg() const { return selected_leg_; }

    // Dönüş: tıklanan istasyonun aktif sağlayıcı indeksi; -1 = tıklama yok.
    // out_leg: tıklanan rota bacağı (overlay indeksi) varsa yazılır.
    // out_lat/out_lon: sağ tık ile seçilen koordinat (varsa).
    int handle_event(const sf::Event& e, int* out_leg = nullptr,
                     double* out_lat = nullptr, double* out_lon = nullptr);
    void draw(sf::RenderTarget& target);

    std::string status() const { return tiles_.status(); }
    double zoom() const { return view_.zoom; }
    bool is_osm() const { return is_osm_; }
    int hover_station() const { return hover_station_; }
    const app::MapOverlay& overlay() const { return overlay_; }
    const OsmDrawStats& draw_stats() const { return stats_; }

    // Otomasyon/test için: bir yerin ekran konumu (görünürlükten bağımsız).
    bool screen_position(int place, float& sx, float& sy) const;
    int station_at_screen(float x, float y, float radius_px = 14.f) const {
        return station_at({x, y}, radius_px);
    }
    bool screen_of_geo(double lat, double lon, float& sx, float& sy) const;
    double center_x() const { return view_.center.x; }
    double center_y() const { return view_.center.y; }

    bool markers = true;
    bool show_network = true;

private:
    bool marker_visible(const StopMarker& m) const;
    struct ClusterHit { float x = 0, y = 0, r = 0; int count = 0; };
    int cluster_at(sf::Vector2f p) const;
    int station_at(sf::Vector2f p, float radius_px = 14.f) const;
    int leg_at(sf::Vector2f p) const;
    int nearest_screen_marker(sf::Vector2f p, float radius) const;
    sf::Vector2f screen_of(const geo::GeoPoint& gp) const;
    sf::Color line_color(const std::string& line) const;

    bool is_osm_;
    MapTileManager tiles_;
    const sf::Font& font_;
    geo::Viewport view_;
    StopLayer layer_;
    std::vector<OsmLine> lines_;
    app::MapOverlay overlay_;
    bool has_overlay_ = false;
    int selected_leg_ = -1;
    int selected_origin_ = -1, selected_dest_ = -1;
    float x_ = 0, y_ = 0, w_ = 800, h_ = 500;
    bool pressed_ = false;
    bool dragged_ = false;
    sf::Vector2i press_{};
    sf::Vector2i last_{};
    int hover_station_ = -1;
    OsmDrawStats stats_;
    std::vector<ClusterHit> clusters_;
    std::uint32_t mode_mask_ = kAllTransitModes;
    bool has_point_ = false;
    double point_lat_ = 0, point_lon_ = 0;
    std::string point_label_;
};

} // namespace rotaist::gui
