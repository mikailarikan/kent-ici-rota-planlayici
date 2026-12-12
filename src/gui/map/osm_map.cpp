#include "osm_map.hpp"
#include <algorithm>
#include <cmath>
#include <cstdio>
#include <string>
#include <unordered_map>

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

// Kesikli çizgi: durak-noktası / şematik / tarihî geometri gerçek ray gibi
// görünmesin diye Official dışındaki sınıflar kesikli çizilir.
void draw_dashed(sf::RenderTarget& t, const std::vector<sf::Vector2f>& pts,
                 float width, sf::Color c, float dash = 10.f, float gap = 7.f) {
    if (pts.size() < 2) return;
    const float period = dash + gap;
    float carry = 0.f;
    for (std::size_t i = 1; i < pts.size(); ++i) {
        const sf::Vector2f a = pts[i - 1], b = pts[i];
        const float dx = b.x - a.x, dy = b.y - a.y;
        const float L = std::sqrt(dx * dx + dy * dy);
        if (L < 0.01f) continue;
        const sf::Vector2f d(dx / L, dy / L);
        float pos = 0.f;
        while (pos < L) {
            const float phase = std::fmod(carry + pos, period);
            const float step = phase < dash ? dash - phase : period - phase;
            const float end = std::min(pos + step, L);
            if (phase < dash) draw_thick(t, a + d * pos, a + d * end, width, c);
            pos = end;
        }
        carry = std::fmod(carry + L, period);
    }
}

// Kaynaklı "#RRGGBB" hat rengi; geçersizse sağlayıcının varsayılan rengi.
sf::Color hex_or(const std::string& hex, sf::Color fallback) {
    if (hex.size() != 7 || hex[0] != '#') return fallback;
    auto h2 = [](char c) {
        if (c >= '0' && c <= '9') return c - '0';
        if (c >= 'a' && c <= 'f') return c - 'a' + 10;
        if (c >= 'A' && c <= 'F') return c - 'A' + 10;
        return -1;
    };
    int v[6];
    for (int i = 0; i < 6; ++i) {
        v[i] = h2(hex[i + 1]);
        if (v[i] < 0) return fallback;
    }
    return sf::Color(static_cast<sf::Uint8>(v[0] * 16 + v[1]),
                     static_cast<sf::Uint8>(v[2] * 16 + v[3]),
                     static_cast<sf::Uint8>(v[4] * 16 + v[5]));
}

float dist_to_segment(sf::Vector2f p, sf::Vector2f a, sf::Vector2f b) {
    const sf::Vector2f ab = b - a;
    const float L2 = ab.x * ab.x + ab.y * ab.y;
    if (L2 < 0.01f) {
        const float dx = p.x - a.x, dy = p.y - a.y;
        return std::sqrt(dx * dx + dy * dy);
    }
    float t = ((p.x - a.x) * ab.x + (p.y - a.y) * ab.y) / L2;
    t = std::max(0.f, std::min(1.f, t));
    const float dx = p.x - (a.x + ab.x * t), dy = p.y - (a.y + ab.y * t);
    return std::sqrt(dx * dx + dy * dy);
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
    lines_ = std::move(lines);
    std::vector<StopMarker> markers;
    markers.reserve(stations.size());
    for (const OsmStation& s : stations) {
        StopMarker m;
        m.place = s.index;
        m.world = s.world;
        const sf::Color c = line_color(s.line);
        m.r = c.r; m.g = c.g; m.b = c.b;
        markers.push_back(m);
    }
    layer_.build(std::move(markers));
}

void OsmMap::set_stop_markers(std::vector<StopMarker> markers) {
    layer_.build(std::move(markers));
}

void OsmMap::clear_stop_markers() { layer_.clear(); }

void OsmMap::set_selected_stops(int origin, int dest) {
    selected_origin_ = origin;
    selected_dest_ = dest;
}

void OsmMap::set_overlay(const app::MapOverlay& ov) {
    overlay_ = ov;
    has_overlay_ = true;
}

void OsmMap::clear_overlay() {
    overlay_ = {};
    has_overlay_ = false;
    selected_leg_ = -1;
}

sf::Vector2f OsmMap::screen_of(const geo::GeoPoint& gp) const {
    const geo::Point p = view_.to_screen(geo::world_from_wgs84(gp));
    return sf::Vector2f((float)p.x, (float)p.y);
}

bool OsmMap::screen_of_geo(double lat, double lon, float& sx, float& sy) const {
    const geo::Point p = view_.to_screen(geo::world_from_wgs84({lat, lon}));
    sx = (float)p.x; sy = (float)p.y;
    return true;
}

bool OsmMap::screen_position(int place, float& sx, float& sy) const {
    const int idx = layer_.find_place(place);
    if (idx < 0) return false;
    const geo::Point q = view_.to_screen(layer_.markers()[idx].world);
    sx = (float)q.x; sy = (float)q.y;
    return true;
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

bool OsmMap::marker_visible(const StopMarker& m) const {
    // Gizlenen durak tıklanamaz: çizim ve tıklama aynı kuralı kullanır.
    if (!m.routable || m.mode_bit == 0) return false;
    if ((m.mode_bit & mode_mask_) == 0) return false;
    if (m.premium) return view_.zoom >= 9.5;
    return view_.zoom >= 14.2;   // otobüs / havalimanı otobüsü
}

int OsmMap::station_at(sf::Vector2f p, float radius_px) const {
    if (layer_.empty() || stats_.clustered) return -1;
    const geo::Point w = view_.to_world({p.x, p.y});
    const double max_world = radius_px / view_.scale();
    std::vector<int> cand;
    layer_.query({w.x - max_world, w.y - max_world}, {w.x + max_world, w.y + max_world}, cand);
    int best = -1;
    double bd = max_world * max_world;
    for (int i : cand) {
        const StopMarker& m = layer_.markers()[i];
        if (!marker_visible(m)) continue;
        const double dx = m.world.x - w.x, dy = m.world.y - w.y;
        const double d = dx * dx + dy * dy;
        if (d <= bd) { bd = d; best = m.place; }
    }
    return best;
}

int OsmMap::cluster_at(sf::Vector2f p) const {
    for (std::size_t i = 0; i < clusters_.size(); ++i) {
        const ClusterHit& c = clusters_[i];
        if (c.count < 2) continue;
        const float dx = p.x - c.x, dy = p.y - c.y;
        if (dx * dx + dy * dy <= (c.r + 2.f) * (c.r + 2.f)) return static_cast<int>(i);
    }
    return -1;
}

void OsmMap::set_selected_point(bool has, double lat, double lon, const std::string& label) {
    has_point_ = has;
    point_lat_ = lat;
    point_lon_ = lon;
    point_label_ = label;
}

void OsmMap::focus_point(double lat, double lon, double zoom) {
    center_on(lat, lon, zoom);
}

int OsmMap::leg_at(sf::Vector2f p) const {
    if (!has_overlay_) return -1;
    int best = -1;
    float bd = 10.f;
    for (int li = 0; li < static_cast<int>(overlay_.legs.size()); ++li) {
        const app::OverlayLeg& leg = overlay_.legs[li];
        if (leg.transfer || leg.walk || leg.points.size() < 2) continue;
        sf::Vector2f prev = screen_of({leg.points.front().x, leg.points.front().y});
        for (std::size_t i = 1; i < leg.points.size(); ++i) {
            const sf::Vector2f cur = screen_of({leg.points[i].x, leg.points[i].y});
            const float d = dist_to_segment(p, prev, cur);
            if (d < bd) { bd = d; best = li; }
            prev = cur;
        }
    }
    return best;
}

int OsmMap::nearest_screen_marker(sf::Vector2f p, float radius) const {
    std::vector<int> visible;
    const geo::Point mn = view_.to_world({0.0, 0.0});
    const geo::Point mx = view_.to_world({(double)w_, (double)h_});
    layer_.query(mn, mx, visible);
    int best = -1;
    float bd = radius;
    for (int i : visible) {
        const geo::Point q = view_.to_screen(layer_.markers()[i].world);
        const float dx = p.x - (float)q.x, dy = p.y - (float)q.y;
        const float d = std::sqrt(dx * dx + dy * dy);
        if (d < bd) { bd = d; best = layer_.markers()[i].place; }
    }
    return best;
}

int OsmMap::handle_event(const sf::Event& e, int* out_leg,
                         double* out_lat, double* out_lon) {
    auto inside = [&](int x, int y) {
        return x >= x_ && x < x_ + w_ && y >= y_ && y < y_ + h_;
    };
    int clicked = -1;
    if (out_leg) *out_leg = -1;
    if (out_lat) *out_lat = 0;
    if (out_lon) *out_lon = 0;
    if (e.type == sf::Event::MouseButtonPressed && e.mouseButton.button == sf::Mouse::Left &&
        inside(e.mouseButton.x, e.mouseButton.y)) {
        pressed_ = true;
        dragged_ = false;
        press_ = {e.mouseButton.x, e.mouseButton.y};
        last_ = press_;
    } else if (e.type == sf::Event::MouseButtonReleased && e.mouseButton.button == sf::Mouse::Right &&
               inside(e.mouseButton.x, e.mouseButton.y) && out_lat && out_lon) {
        // Sağ tık: haritadan gerçek koordinat seç (adres/kurum yerine).
        const geo::Point w = view_.to_world({(double)e.mouseButton.x, (double)e.mouseButton.y});
        const geo::GeoPoint g = geo::wgs84_from_world(w);
        *out_lat = g.lat;
        *out_lon = g.lon;
    } else if (e.type == sf::Event::MouseButtonReleased && e.mouseButton.button == sf::Mouse::Left) {
        if (pressed_ && !dragged_ && inside(e.mouseButton.x, e.mouseButton.y)) {
            const sf::Vector2f p((float)e.mouseButton.x, (float)e.mouseButton.y);
            int leg = -1;
            // Tutarlı öncelik: çizilmiş tekil durak > çizilmiş küme > rota çizgisi.
            clicked = station_at(p, 10.f);
            if (clicked < 0) {
                const int ci = cluster_at(p);
                if (ci >= 0) {
                    view_.zoom_at({(double)p.x, (double)p.y},
                                  std::min(19.0, view_.zoom + 1.8));
                    view_.center.x = std::clamp(view_.center.x, 0., 1.);
                    view_.center.y = std::clamp(view_.center.y, 0., 1.);
                } else {
                    leg = leg_at(p);
                }
            }
            if (out_leg) *out_leg = leg;
        }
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
        if (view_.zoom < 12.5) hover_station_ = -1;   // küme modunda tekil hover yok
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

    // Rota overlay'i: yalnız kaynaklı/etiketli sürüş geometrisi çizilir.
    if (has_overlay_ && overlay_.geographic) {
        for (std::size_t li = 0; li < overlay_.legs.size(); ++li) {
            const app::OverlayLeg& leg = overlay_.legs[li];
            if (leg.transfer || leg.walk || leg.points.size() < 2) continue;
            const sf::Color c = hex_or(leg.color, line_color(leg.line));
            const bool selected = static_cast<int>(li) == selected_leg_;
            std::vector<sf::Vector2f> pts;
            pts.reserve(leg.points.size());
            for (const app::MapPoint& p : leg.points) pts.push_back(screen_of({p.x, p.y}));
            const bool solid = leg.geometry == app::LegGeometry::Official;
            if (solid) {
                for (std::size_t i = 1; i < pts.size(); ++i)
                    draw_thick(t, pts[i - 1], pts[i], selected ? 14.f : 10.f,
                               sf::Color(c.r, c.g, c.b, 70));
                for (std::size_t i = 1; i < pts.size(); ++i)
                    draw_thick(t, pts[i - 1], pts[i], selected ? 8.f : 6.f, c);
            } else {
                for (std::size_t i = 1; i < pts.size(); ++i)
                    draw_thick(t, pts[i - 1], pts[i], selected ? 12.f : 9.f,
                               sf::Color(c.r, c.g, c.b, 55));
                draw_dashed(t, pts, selected ? 6.f : 4.5f, c);
            }
        }
        // Rota üzerindeki duraklar (biniş..iniş). 22 bin durağın tamamı değil,
        // yalnız hesaplanan rotanın durakları çizilir.
        for (const app::OverlayLeg& leg : overlay_.legs) {
            if (leg.transfer || leg.stop_points.empty()) continue;
            const sf::Color c = hex_or(leg.color, line_color(leg.line));
            for (const app::MapPoint& p : leg.stop_points) {
                const sf::Vector2f q = screen_of({p.x, p.y});
                sf::CircleShape dot(3.f);
                dot.setOrigin(3.f, 3.f);
                dot.setPosition(q);
                dot.setFillColor(sf::Color::White);
                dot.setOutlineColor(c);
                dot.setOutlineThickness(1.5f);
                t.draw(dot);
            }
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

    // ---- Durak katmanı: tür/zoom filtresi + viewport culling + sade kümeleme ----
    stats_ = OsmDrawStats{};
    stats_.total_stops = layer_.size();
    clusters_.clear();
    const bool route_active = has_overlay_ && overlay_.geographic && !overlay_.legs.empty();
    if (markers && !layer_.empty()) {
        std::vector<int> visible;
        const geo::Point mn = view_.to_world({0.0, 0.0});
        const geo::Point mx = view_.to_world({(double)w_, (double)h_});
        layer_.query(mn, mx, visible);
        stats_.visible_stops = visible.size();
        std::vector<int> shown;
        shown.reserve(visible.size());
        for (int i : visible)
            if (marker_visible(layer_.markers()[i])) shown.push_back(i);
        stats_.filtered_stops = shown.size();
        // Yalnız çok yoğun görünümde kümele; varsayılan İstanbul görünümünde
        // metro/Marmaray/metrobüs istasyonları tek tek görünür.
        const bool clustered = shown.size() > 500 && view_.zoom < 13.5;
        stats_.clustered = clustered;
        auto alpha_for = [&](const StopMarker& m) -> sf::Uint8 {
            if (!route_active) return 255;
            if (m.place == selected_origin_ || m.place == selected_dest_) return 255;
            return 70;
        };

        if (clustered) {
            struct Cell { int first = -1; int count = 0; };
            std::unordered_map<std::uint64_t, Cell> cells;
            const int cell_px = 46;
            cells.reserve(shown.size() / 2 + 8);
            for (int i : shown) {
                const StopMarker& m = layer_.markers()[i];
                const geo::Point q = view_.to_screen(m.world);
                const long long cx = (long long)(q.x / cell_px);
                const long long cy = (long long)(q.y / cell_px);
                const std::uint64_t k =
                    (std::uint64_t)(std::uint32_t)cx << 32 | (std::uint32_t)cy;
                auto& c = cells[k];
                if (c.first < 0) c.first = i;
                ++c.count;
            }
            for (const auto& [k, c] : cells) {
                (void)k;
                const StopMarker& m = layer_.markers()[c.first];
                const geo::Point q = view_.to_screen(m.world);
                // Bütün hücreler aynı sade nokta olarak çizilir: küme sayısı
                // yazılmaz, büyük/koyu daire çizilmez. Toplama yalnız görünür
                // alanı ve çizim maliyetini sınırlamak için arka planda kalır.
                sf::CircleShape dot(4.f);
                dot.setOrigin(4.f, 4.f);
                dot.setPosition((float)q.x, (float)q.y);
                dot.setFillColor(sf::Color::White);
                dot.setOutlineColor(sf::Color(m.r, m.g, m.b, alpha_for(m)));
                dot.setOutlineThickness(2.f);
                t.draw(dot);
                // Birden fazla duraklı hücre tıklanınca bir kademe yakınlaşır.
                if (c.count > 1)
                    clusters_.push_back(ClusterHit{(float)q.x, (float)q.y, 6.f, c.count});
            }
            stats_.clusters = cells.size();
            stats_.drawn_markers = cells.size();
        } else {
            auto draw_marker = [&](int i, bool hover) {
                const StopMarker& m = layer_.markers()[i];
                const geo::Point q = view_.to_screen(m.world);
                if (q.x < x_ || q.y < y_ || q.x > x_ + w_ || q.y > y_ + h_) return;
                const float rad = hover ? 6.f : 4.f;
                sf::CircleShape c(rad);
                c.setOrigin(rad, rad);
                c.setPosition((float)q.x, (float)q.y);
                c.setFillColor(sf::Color::White);
                c.setOutlineColor(sf::Color(m.r, m.g, m.b, alpha_for(m)));
                c.setOutlineThickness(2.f);
                t.draw(c);
            };
            for (int i : shown) draw_marker(i, false);
            stats_.drawn_markers = shown.size();
            if (hover_station_ >= 0) {
                const int idx = layer_.find_place(hover_station_);
                if (idx >= 0) draw_marker(idx, true);
            }
        }
        // Seçili başlangıç/varış her zoom seviyesinde belirgin kalır.
        auto ring = [&](int place, sf::Color col) {
            const int idx = layer_.find_place(place);
            if (idx < 0) return;
            const geo::Point q = view_.to_screen(layer_.markers()[idx].world);
            sf::CircleShape r(9.f);
            r.setOrigin(9.f, 9.f);
            r.setPosition((float)q.x, (float)q.y);
            r.setFillColor(sf::Color::Transparent);
            r.setOutlineColor(col);
            r.setOutlineThickness(2.5f);
            t.draw(r);
        };
        if (selected_origin_ >= 0) ring(selected_origin_, sf::Color(30, 170, 95));
        if (selected_dest_ >= 0) ring(selected_dest_, sf::Color(215, 45, 50));
    }

    // Haritadan seçilen adres/kurum/koordinat işareti.
    if (has_point_) {
        const sf::Vector2f q = screen_of({point_lat_, point_lon_});
        sf::CircleShape pin(8.f, 12);
        pin.setOrigin(8.f, 8.f);
        pin.setPosition(q);
        pin.setFillColor(sf::Color(255, 168, 30));
        pin.setOutlineColor(sf::Color(40, 40, 40));
        pin.setOutlineThickness(1.5f);
        t.draw(pin);
        if (!point_label_.empty()) {
            sf::Text label(sf::String::fromUtf8(point_label_.begin(), point_label_.end()), font_, 12);
            label.setFillColor(sf::Color(25, 30, 35));
            const sf::FloatRect b = label.getLocalBounds();
            sf::RectangleShape box({b.width + 8.f, b.height + 6.f});
            box.setPosition(q.x + 12.f, q.y - 10.f);
            box.setFillColor(sf::Color(255, 255, 255, 235));
            t.draw(box);
            label.setPosition(q.x + 16.f, q.y - 8.f);
            t.draw(label);
        }
    }

    // Rota çizgisi ve uçları küme işaretlerinin ÜSTÜNDE kalmalı; aksi halde
    // şehir ölçeğinde kümeler rotayı gizler. Aynı stil kısa bir kez yeniden
    // çizilir (dolgu/parıltı tekrarı yok).
    if (has_overlay_ && overlay_.geographic) {
        for (std::size_t li = 0; li < overlay_.legs.size(); ++li) {
            const app::OverlayLeg& leg = overlay_.legs[li];
            if (leg.points.size() < 2) continue;
            const bool selected = static_cast<int>(li) == selected_leg_;
            std::vector<sf::Vector2f> pts;
            pts.reserve(leg.points.size());
            for (const app::MapPoint& p : leg.points) pts.push_back(screen_of({p.x, p.y}));
            if (leg.walk) {
                // Konum bağlantısı: kesikli ve turuncu; gerçek yaya yolu değil.
                draw_dashed(t, pts, selected ? 4.5f : 3.5f, sf::Color(255, 168, 30, 230), 7.f, 6.f);
                continue;
            }
            if (leg.transfer) continue;
            const sf::Color c = hex_or(leg.color, line_color(leg.line));
            const bool solid = leg.geometry == app::LegGeometry::Official;
            if (solid) {
                for (std::size_t i = 1; i < pts.size(); ++i)
                    draw_thick(t, pts[i - 1], pts[i], selected ? 7.f : 5.f, c);
            } else {
                draw_dashed(t, pts, selected ? 5.f : 4.f, c);
            }
        }
        for (const app::MapPoint& p : overlay_.transfers) {
            const sf::Vector2f q = screen_of({p.x, p.y});
            sf::CircleShape d(6.f, 4);
            d.setOrigin(6.f, 6.f); d.setPosition(q); d.setRotation(45.f);
            d.setFillColor(sf::Color(255, 168, 30));
            d.setOutlineColor(sf::Color::White); d.setOutlineThickness(1.5f);
            t.draw(d);
        }
        auto endpoint = [&](const app::MapPoint& p, sf::Color col) {
            sf::CircleShape c(8.f);
            c.setOrigin(8.f, 8.f);
            c.setPosition(screen_of({p.x, p.y}));
            c.setFillColor(col);
            c.setOutlineColor(sf::Color::White);
            c.setOutlineThickness(2.f);
            t.draw(c);
        };
        if (overlay_.has_start) endpoint(overlay_.start, sf::Color(30, 170, 95));
        if (overlay_.has_end) endpoint(overlay_.end, sf::Color(215, 45, 50));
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
