// ============================================================================
// RotaİST — gui/map/osm_map.hpp
// OSM raster haritası + doğrulanmış ağ çizgileri + ortak RouteResult overlay'i.
// Artık transit::TransitGraph'a bağımlı değildir; demo ve gerçek profillerin
// ortak MapOverlay modelini tüketir. Aktarma geometrisi uydurulmaz.
// ============================================================================
#pragma once
#include "tile_manager.hpp"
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

class OsmMap {
public:
    OsmMap(TileConfig config, const sf::Font& font);

    void set_rect(float x, float y, float w, float h);
    void reset();
    void center_on(double lat, double lon, double zoom);

    void set_network(std::vector<OsmStation> stations, std::vector<OsmLine> lines);
    void set_overlay(const app::MapOverlay& ov);
    void clear_overlay();
    bool fit_overlay();
    void focus_leg(int overlay_leg);
    void set_selected_leg(int overlay_leg) { selected_leg_ = overlay_leg; }

    // Dönüş: tıklanan istasyonun aktif sağlayıcı indeksi; -1 = tıklama yok.
    int handle_event(const sf::Event& e);
    void draw(sf::RenderTarget& target);

    std::string status() const { return tiles_.status(); }
    double zoom() const { return view_.zoom; }
    bool is_osm() const { return is_osm_; }
    int hover_station() const { return hover_station_; }
    const app::MapOverlay& overlay() const { return overlay_; }

    bool markers = true;
    bool show_network = true;

private:
    int station_at(sf::Vector2f p) const;
    sf::Vector2f screen_of(const geo::GeoPoint& gp) const;
    sf::Color line_color(const std::string& line) const;

    bool is_osm_;
    MapTileManager tiles_;
    const sf::Font& font_;
    geo::Viewport view_;
    std::vector<OsmStation> stations_;
    std::vector<OsmLine> lines_;
    app::MapOverlay overlay_;
    bool has_overlay_ = false;
    int selected_leg_ = -1;
    float x_ = 0, y_ = 0, w_ = 800, h_ = 500;
    bool pressed_ = false;
    bool dragged_ = false;
    sf::Vector2i press_{};
    sf::Vector2i last_{};
    int hover_station_ = -1;
};

} // namespace rotaist::gui
