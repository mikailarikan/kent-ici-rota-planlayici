// ============================================================================
// RotaİST — gui/map_view.hpp
// Şematik harita görünümü: SFML ile çizim, zoom/pan, isabet testi, rota
// vurgusu (akan kesik animasyonu), kapalı segment ve yoğunluk katmanları.
// Çekirdeği bilmez; yalnızca Network'i okur ve GuiState'e yazar.
//
// ETKİLEŞİM MODELİ:
//  * Sol tuş bas → bırak (sürükleme eşiği aşılmadı) = TIKLAMA:
//      durak üstündeyse seçim kartı açılır (Başlangıç/Varış/Bilgi),
//      düzenleme modunda segment üstündeyse kapat/aç.
//  * Sol tuş bas → eşik (6px) aşılırsa = SÜRÜKLEME (pan); tıklama sayılmaz.
//  * Sağ tuş: düzenleme modunda yoğunluk döngüsü; değilse hızlı "varış yap".
//  * Birden çok durak tıklama yarıçapındaysa kart, en yakınları listeler.
// ============================================================================
#pragma once
#include "state.hpp"
#include "../model/network.hpp"
#include <SFML/Graphics.hpp>
#include <functional>

namespace rotaist::gui {

struct MapAction {
    enum Type { None, SetOrigin, SetDest, ToggleSegment, CycleCongestion, OpenStation, SelectLeg, PickPoint };
    Type type = None;
    int stop = -1;
    int ride = -1;
    int leg = -1;              // SelectLeg: RouteResult.overlay.legs indeksi
    double lat = 0, lon = 0;   // PickPoint: haritadan seçilen koordinat
};

// Harita üstünde açılan durak seçim kartının durumu (çizimi main_gui yapar).
struct StopCard {
    bool open = false;
    int stop = -1;                              // seçili durak (aday listesi çözüldüyse)
    ds::DynamicArray<int> candidates;           // >1 ise önce aday listesi gösterilir
    sf::Vector2f pos{0, 0};                     // kart çapası (ekran koordinatı)
};

class MapView {
public:
    MapView(const Network& net, const sf::Font& font) : net_(net), font_(font) {}

    void set_rect(float x, float y, float w, float h) { rx_ = x; ry_ = y; rw_ = w; rh_ = h; }
    void fit();                                  // ağı ekrana sığdır
    void focus_leg(const app::MapOverlay& ov, int overlay_leg); // seçili RouteResult bacağı
    void focus_route(const app::MapOverlay& ov); // rotaya kadraj

    MapAction handle_event(const sf::Event& e, GuiState& st);
    void update(float dt, GuiState& st);
    void draw(sf::RenderTarget& target, const GuiState& st);

    int hover_stop() const { return hover_stop_; }
    int hover_ride() const { return hover_ride_; }
    sf::Vector2f mouse() const { return mouse_; }
    float zoom() const { return zoom_; }
    bool dragging() const { return dragging_; }

    // Seçim kartı (main_gui çizer; kart aksiyonları state'i günceller).
    const StopCard& card() const { return card_; }
    void close_card() { card_.open = false; card_.stop = -1; card_.candidates.clear(); }
    void pick_card_candidate(int stop) { card_.stop = stop; card_.candidates.clear(); }
    void open_card_for(int stop);   // programatik kart (demo/doğrulama)

    // Tıklama yarıçapındaki duraklar (en yakın önce). Ekran uzayı, px.
    ds::DynamicArray<int> stops_near(sf::Vector2f p, float radius = 14.f) const;

    sf::Vector2f to_screen(float wx, float wy) const {
        return sf::Vector2f(wx * zoom_ + ox_, wy * zoom_ + oy_);
    }

private:
    void draw_thick(sf::RenderTarget& t, sf::Vector2f a, sf::Vector2f b, float width, sf::Color c);
    void draw_polyline(sf::RenderTarget& t, const ds::DynamicArray<sf::Vector2f>& pts, float width, sf::Color c, bool dashed = false);
    void draw_route(sf::RenderTarget& t, const app::RouteResult& r, const GuiState& st);
    int stop_at(sf::Vector2f p) const;
    int ride_at(sf::Vector2f p) const;
    int leg_at(const app::MapOverlay& ov, sf::Vector2f p) const;
    static float dist_to_segment(sf::Vector2f p, sf::Vector2f a, sf::Vector2f b);

    const Network& net_;
    const sf::Font& font_;
    float rx_ = 0, ry_ = 0, rw_ = 800, rh_ = 600;
    float zoom_ = 1.f, ox_ = 0, oy_ = 0;
    // Tıkla/sürükle ayrımı durumu
    bool pressed_ = false;          // sol tuş basılı (henüz sürükleme değil)
    bool dragging_ = false;         // eşik aşıldı → pan
    sf::Vector2f press_pos_{0, 0};
    sf::Vector2f pan_offset_start_{0, 0};
    int press_stop_ = -1;           // basış anında altındaki durak
    int press_ride_ = -1;           // basış anında altındaki segment
    sf::Vector2f mouse_;
    int hover_stop_ = -1, hover_ride_ = -1;
    StopCard card_;
};

} // namespace rotaist::gui
