#include "osm_map.hpp"
#include <algorithm>
#include <cmath>

namespace rotaist::gui {
namespace {

void draw_thick(sf::RenderTarget& t, sf::Vector2f a, sf::Vector2f b, float width, sf::Color c) {
    const float dx = b.x - a.x, dy = b.y - a.y;
    const float len = std::sqrt(dx * dx + dy * dy);
    if (len < 0.01f) return;
    sf::RectangleShape line({len, width});
    line.setOrigin(0.f, width / 2.f);
    line.setPosition(a);
    line.setRotation(std::atan2(dy, dx) * 180.f / 3.14159265358979323846f);
    line.setFillColor(c);
    t.draw(line);
    sf::CircleShape cap(width / 2.f);
    cap.setOrigin(width / 2.f, width / 2.f);
    cap.setFillColor(c);
    cap.setPosition(a); t.draw(cap);
    cap.setPosition(b); t.draw(cap);
}

} // namespace

OsmMap::OsmMap(TileConfig cfg, const sf::Font& font)
    : is_osm_(cfg.url.rfind("https://tile.openstreetmap.org/", 0) == 0),
      tiles_(std::move(cfg)), font_(font) {
    reset();
}

void OsmMap::set_rect(float x, float y, float w, float h) {
    x_ = x; y_ = y;
    w_ = std::max(1.f, w); h_ = std::max(1.f, h);
    view_.width = w_; view_.height = h_;
}

void OsmMap::reset() { center_on(41.025, 28.98, 11); }

void OsmMap::center_on(double lat, double lon, double z) {
    view_.center = geo::world_from_wgs84({lat, lon});
    view_.zoom = std::clamp(z, 2., 19.);
    view_.width = w_; view_.height = h_;
}

void OsmMap::set_network(std::vector<OsmStation> stations, std::vector<OsmLine> lines) {
    stations_ = std::move(stations);
    lines_ = std::move(lines);
}

void OsmMap::set_overlay(const app::MapOverlay& ov) {
    overlay_ = ov;
    has_overlay_ = true;
}

void OsmMap::clear_overlay() {
    overlay_ = {};
    has_overlay_ = false;
}

sf::Vector2f OsmMap::screen_of(const geo::GeoPoint& gp) const {
    const geo::Point p = view_.to_screen(geo::world_from_wgs84(gp));
    return sf::Vector2f((float)p.x, (float)p.y);
}

bool OsmMap::fit_overlay() {
    if (!has_overlay_ || !overlay_.geographic || overlay_.route.empty()) return false;
    std::vector<geo::GeoPoint> pts;
    pts.reserve(overlay_.route.size());
    for (const app::MapPoint& p : overlay_.route) pts.push_back({p.x, p.y});
    return geo::fit_points(view_, pts, 56);
}

void OsmMap::focus_leg(int overlay_leg) {
    if (!has_overlay_ || overlay_leg < 0 ||
        overlay_leg >= static_cast<int>(overlay_.legs.size())) return;
    const app::OverlayLeg& leg = overlay_.legs[overlay_leg];
    std::vector<geo::GeoPoint> pts;
    for (const app::MapPoint& p : leg.points) pts.push_back({p.x, p.y});
    if (pts.size() < 2 && leg.has_from_to) {
        pts.push_back({leg.from.x, leg.from.y});
        pts.push_back({leg.to.x, leg.to.y});
    }
    if (pts.size() >= 2) geo::fit_points(view_, pts, 72);
}

int OsmMap::station_at(sf::Vector2f p) const {
    int best = -1;
    float bd = 14.f;
    for (const OsmStation& s : stations_) {
        const geo::Point q = view_.to_screen(s.world);
        const float d = std::sqrt((p.x - (float)q.x) * (p.x - (float)q.x) +
                                  (p.y - (float)q.y) * (p.y - (float)q.y));
        if (d < bd) { bd = d; best = s.index; }
    }
    return best;
}

int OsmMap::handle_event(const sf::Event& e) {
    auto inside = [&](int x, int y) {
        return x >= x_ && x < x_ + w_ && y >= y_ && y < y_ + h_;
    };
    int clicked = -1;
    if (e.type == sf::Event::MouseButtonPressed && e.mouseButton.button == sf::Mouse::Left &&
        inside(e.mouseButton.x, e.mouseButton.y)) {
        pressed_ = true;
        dragged_ = false;
        press_ = {e.mouseButton.x, e.mouseButton.y};
        last_ = press_;
    } else if (e.type == sf::Event::MouseButtonReleased && e.mouseButton.button == sf::Mouse::Left) {
        if (pressed_ && !dragged_ && inside(e.mouseButton.x, e.mouseButton.y))
            clicked = station_at({(float)e.mouseButton.x, (float)e.mouseButton.y});
        pressed_ = false;
        dragged_ = false;
    } else if (e.type == sf::Event::MouseMoved) {
        if (pressed_) {
            sf::Vector2i now(e.mouseMove.x, e.mouseMove.y);
            if (std::abs(now.x - press_.x) > 4 || std::abs(now.y - press_.y) > 4) dragged_ = true;
            if (dragged_) {
                view_.pan(now.x - last_.x, now.y - last_.y);
                last_ = now;
                view_.center.x = std::clamp(view_.center.x, 0., 1.);
                view_.center.y = std::clamp(view_.center.y, 0., 1.);
            }
        }
        if (inside(e.mouseMove.x, e.mouseMove.y))
            hover_station_ = station_at({(float)e.mouseMove.x, (float)e.mouseMove.y});
        else
            hover_station_ = -1;
    } else if (e.type == sf::Event::MouseWheelScrolled &&
               inside(e.mouseWheelScroll.x, e.mouseWheelScroll.y)) {
        view_.zoom_at({e.mouseWheelScroll.x - x_, e.mouseWheelScroll.y - y_},
                      std::clamp(view_.zoom + e.mouseWheelScroll.delta, 2., 19.));
        view_.center.x = std::clamp(view_.center.x, 0., 1.);
        view_.center.y = std::clamp(view_.center.y, 0., 1.);
    }
    if (e.type == sf::Event::LostFocus) { pressed_ = false; dragged_ = false; }
    return clicked;
}

sf::Color OsmMap::line_color(const std::string& line) const {
    if (line == "M1B" || line == "M1A") return sf::Color(230, 48, 52);
    if (line == "M4") return sf::Color(231, 45, 120);
    if (line == "M7") return sf::Color(120, 65, 190);
    if (line == "B1") return sf::Color(0, 120, 180);
    return sf::Color(90, 120, 150);
}

void OsmMap::draw(sf::RenderTarget& t) {
    auto placements = visible_tiles(view_);
    tiles_.update(placements);
    const sf::View old = t.getView();
    const sf::Vector2u sz = t.getSize();
    sf::View clip(sf::FloatRect(0, 0, w_, h_));
    clip.setViewport(sf::FloatRect(x_ / sz.x, y_ / sz.y, w_ / sz.x, h_ / sz.y));
    t.setView(clip);

    sf::RectangleShape bg({w_, h_});
    bg.setFillColor(sf::Color(218, 224, 221));
    t.draw(bg);
    for (const auto& p : placements) {
        if (const sf::Texture* tex = tiles_.texture(p.key)) {
            sf::Sprite sprite(*tex);
            sprite.setPosition((float)p.x, (float)p.y);
            sprite.setScale((float)p.size / 256, (float)p.size / 256);
            t.draw(sprite);
        } else {
            sf::RectangleShape box({(float)p.size - 1, (float)p.size - 1});
            box.setPosition((float)p.x, (float)p.y);
            box.setFillColor(sf::Color(208, 216, 214));
            box.setOutlineThickness(1);
            box.setOutlineColor(sf::Color(192, 201, 199));
            t.draw(box);
        }
    }

    // Doğrulanmış ağ çizgileri (rota yokken de görünür).
    if (show_network) {
        for (const OsmLine& line : lines_) {
            const sf::Color c = line_color(line.id);
            for (std::size_t i = 1; i < line.points.size(); ++i) {
                const geo::Point a = view_.to_screen(line.points[i - 1]);
                const geo::Point b = view_.to_screen(line.points[i]);
                draw_thick(t, {(float)a.x, (float)a.y}, {(float)b.x, (float)b.y}, 4.5f,
                           sf::Color(c.r, c.g, c.b, 210));
            }
        }
    }

    // Rota overlay'i: yalnız doğrulanmış sürüş geometrisi çizilir.
    if (has_overlay_ && overlay_.geographic) {
        for (std::size_t li = 0; li < overlay_.legs.size(); ++li) {
            const app::OverlayLeg& leg = overlay_.legs[li];
            if (leg.transfer || leg.points.size() < 2) continue;
            const sf::Color c = line_color(leg.line);
            const bool selected = static_cast<int>(li) == selected_leg_;
            std::vector<sf::Vector2f> pts;
            pts.reserve(leg.points.size());
            for (const app::MapPoint& p : leg.points) pts.push_back(screen_of({p.x, p.y}));
            for (std::size_t i = 1; i < pts.size(); ++i)
                draw_thick(t, pts[i - 1], pts[i], selected ? 14.f : 10.f,
                           sf::Color(c.r, c.g, c.b, 70));
            for (std::size_t i = 1; i < pts.size(); ++i)
                draw_thick(t, pts[i - 1], pts[i], selected ? 8.f : 6.f, c);
        }
        for (const app::MapPoint& p : overlay_.transfers) {
            sf::Vector2f q = screen_of({p.x, p.y});
            sf::CircleShape c(7.f, 4);
            c.setOrigin(7.f, 7.f); c.setPosition(q); c.setRotation(45.f);
            c.setFillColor(sf::Color(255, 168, 30));
            c.setOutlineColor(sf::Color::White); c.setOutlineThickness(1.5f);
            t.draw(c);
        }
        if (overlay_.has_start) {
            sf::CircleShape c(9.f);
            c.setOrigin(9.f, 9.f); c.setPosition(screen_of({overlay_.start.x, overlay_.start.y}));
            c.setFillColor(sf::Color(30, 170, 95));
            c.setOutlineColor(sf::Color::White); c.setOutlineThickness(2.f);
            t.draw(c);
        }
        if (overlay_.has_end) {
            sf::CircleShape c(9.f);
            c.setOrigin(9.f, 9.f); c.setPosition(screen_of({overlay_.end.x, overlay_.end.y}));
            c.setFillColor(sf::Color(215, 45, 50));
            c.setOutlineColor(sf::Color::White); c.setOutlineThickness(2.f);
            t.draw(c);
        }
    }

    // Servis noktası işaretleri.
    if (markers && view_.zoom >= 9.5) {
        for (const OsmStation& s : stations_) {
            const geo::Point q = view_.to_screen(s.world);
            if (q.x < x_ || q.y < y_ || q.x > x_ + w_ || q.y > y_ + h_) continue;
            const bool hover = s.index == hover_station_;
            sf::CircleShape c(hover ? 6.f : 4.f);
            c.setOrigin(c.getRadius(), c.getRadius());
            c.setPosition((float)q.x, (float)q.y);
            c.setFillColor(sf::Color::White);
            c.setOutlineColor(line_color(s.line));
            c.setOutlineThickness(2.f);
            t.draw(c);
        }
    }

    // OSM atfı her zaman haritanın üstünde.
    sf::Text text("", font_, 13);
    const std::string attribution = is_osm_ ? "© OpenStreetMap contributors"
                                            : "Özel karo sağlayıcısı — test/yapılandırma";
    text.setString(sf::String::fromUtf8(attribution.begin(), attribution.end()));
    text.setFillColor(sf::Color(20, 25, 25));
    text.setPosition(5, std::max(0.f, h_ - 37));
    const std::string link_text = is_osm_ ? "https://www.openstreetmap.org/copyright"
                                          : "Sağlayıcı lisans koşullarını kontrol edin";
    sf::Text link(sf::String::fromUtf8(link_text.begin(), link_text.end()), font_, 11);
    link.setFillColor(sf::Color(40, 65, 95));
    link.setPosition(5, std::max(0.f, h_ - 18));
    sf::RectangleShape a({std::min(w_, std::max(text.getLocalBounds().width, link.getLocalBounds().width) + 12), 37});
    a.setPosition(0, std::max(0.f, h_ - 37));
    a.setFillColor(sf::Color(255, 255, 255, 230));
    t.draw(a); t.draw(text); t.draw(link);
    t.setView(old);
}

} // namespace rotaist::gui
