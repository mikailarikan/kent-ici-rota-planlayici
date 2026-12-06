#pragma once
#include "tile_manager.hpp"
#include "../../transit/transit.hpp"
#include <SFML/Graphics.hpp>
#include <string>
#include <vector>
namespace rotaist::gui {
class OsmMap {
public:
    OsmMap(TileConfig config, const sf::Font& font, const std::string& data_dir);
    void set_rect(float x,float y,float w,float h);
    void reset();
    void center_on(double lat,double lon,double zoom);
    void set_route(const transit::TransitGraph* graph,const transit::Route& route);
    void fit_route(int edge_id = -1);
    void focus_leg(int step_index);
    void select_edge(int edge_id) {selected_edge_=edge_id;}
    void handle_event(const sf::Event& e);
    void draw(sf::RenderTarget& target);
    std::string status() const { return tiles_.status(); }
    double zoom() const {return view_.zoom;}
    bool markers=true;
    bool is_osm() const {return is_osm_;}
private:
    struct Marker {geo::Point world;};
    const transit::TransitGraph* route_graph_=nullptr;
    transit::Route route_;
    int selected_edge_=-1;
    std::vector<int> selected_leg_;
    bool is_osm_;
    MapTileManager tiles_;
    const sf::Font& font_;
    geo::Viewport view_;
    std::vector<Marker> stations_;
    float x_=0,y_=0,w_=800,h_=500;
    bool pressed_=false;
    sf::Vector2i last_{};
};
}
