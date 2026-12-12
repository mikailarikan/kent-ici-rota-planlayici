// ============================================================================
// RotaİST — gui/unified_map.hpp
// Tek harita cephesi: şematik demo haritası (MapView) ve OSM raster haritası
// (OsmMap) aynı olay/çizim arayüzünün arkasında. Ana GUI hangi haritanın
// etkin olduğunu bilmek zorunda kalmaz; profil değişimi yalnız set_style çağırır.
// ============================================================================
#pragma once
#include "state.hpp"
#include "map_view.hpp"
#include "map/osm_map.hpp"

namespace rotaist::gui {

enum class MapStyle { Schematic, Osm };

class UnifiedMap {
public:
    UnifiedMap(MapView& schematic, OsmMap& osm) : schematic_(schematic), osm_(osm) {}

    void set_rect(float x, float y, float w, float h) {
        schematic_.set_rect(x, y, w, h);
        osm_.set_rect(x, y, w, h);
    }
    void set_style(MapStyle s) { style_ = s; }
    MapStyle style() const { return style_; }
    bool geographic() const { return style_ == MapStyle::Osm; }

    MapAction handle_event(const sf::Event& e, GuiState& st) {
        if (style_ == MapStyle::Schematic) return schematic_.handle_event(e, st);
        MapAction act;
        int leg = -1;
        double lat = 0, lon = 0;
        const int place = osm_.handle_event(e, &leg, &lat, &lon);
        if (place >= 0) { act.type = MapAction::OpenStation; act.stop = place; }
        else if (leg >= 0) { act.type = MapAction::SelectLeg; act.leg = leg; }
        else if (lat != 0.0 || lon != 0.0) {
            act.type = MapAction::PickPoint;
            act.lat = lat;
            act.lon = lon;
        }
        return act;
    }
    void update(float dt, GuiState& st) {
        if (style_ == MapStyle::Schematic) schematic_.update(dt, st);
        else st.dash_offset += dt * 26.f;
    }
    void draw(sf::RenderTarget& target, const GuiState& st) {
        if (style_ == MapStyle::Schematic) schematic_.draw(target, st);
        else osm_.draw(target);
    }

    void fit() {
        if (style_ == MapStyle::Schematic) schematic_.fit();
        else osm_.reset();
    }
    void focus_route(const app::MapOverlay& ov) {
        if (style_ == MapStyle::Schematic) schematic_.focus_route(ov);
        else osm_.fit_overlay();
    }
    void focus_leg(int overlay_leg) {
        if (style_ == MapStyle::Schematic) {
            if (const app::RouteResult* r = current_) schematic_.focus_leg(r->overlay, overlay_leg);
        } else {
            osm_.focus_leg(overlay_leg);
        }
    }
    void set_selected_leg(int overlay_leg) {
        osm_.set_selected_leg(overlay_leg);
    }
    void set_current(const app::RouteResult* r) { current_ = r; }
    void set_selected_stops(int origin, int dest) { osm_.set_selected_stops(origin, dest); }
    void set_selected_point(bool has, double lat, double lon, const std::string& label) {
        osm_.set_selected_point(has, lat, lon, label);
    }
    void set_mode_mask(std::uint32_t mask) { osm_.set_mode_mask(mask); }
    void focus_point(double lat, double lon, double zoom = 15.5) { osm_.focus_point(lat, lon, zoom); }

    void set_overlay(const app::MapOverlay& ov) { osm_.set_overlay(ov); }
    void clear_overlay() { osm_.clear_overlay(); }

    // Şematik harita kartı (yalnız demo).
    const StopCard& card() const { return schematic_.card(); }
    void close_card() { schematic_.close_card(); }
    void open_card_for(int stop) { schematic_.open_card_for(stop); }
    bool has_card() const { return style_ == MapStyle::Schematic && schematic_.card().open; }

    int hover_stop() const {
        return style_ == MapStyle::Schematic ? schematic_.hover_stop() : osm_.hover_station();
    }
    int hover_ride() const { return style_ == MapStyle::Schematic ? schematic_.hover_ride() : -1; }
    float zoom() const { return style_ == MapStyle::Schematic ? schematic_.zoom() : (float)osm_.zoom(); }
    std::string status() const { return style_ == MapStyle::Schematic ? std::string() : osm_.status(); }
    bool osm_mode() const { return style_ == MapStyle::Osm; }
    OsmMap& osm() { return osm_; }

private:
    MapView& schematic_;
    OsmMap& osm_;
    MapStyle style_ = MapStyle::Osm;
    const app::RouteResult* current_ = nullptr;
};

} // namespace rotaist::gui
