// ============================================================================
// RotaİST — gui/map_view.cpp
// Harita çizimi ve etkileşim. Tüm çizim ekran uzayında yapılır (etiketler ve
// durak noktaları zoom'dan bağımsız sabit boyutta kalır — gerçek harita hissi).
// ============================================================================
#include "map_view.hpp"
#include <cmath>
#include <algorithm>

namespace rotaist::gui {

static sf::Color hex_color(const std::string& hex, sf::Uint8 alpha = 255) {
    if (hex.size() == 7 && hex[0] == '#') {
        auto h2 = [](char c) { return c <= '9' ? c - '0' : (c | 32) - 'a' + 10; };
        return sf::Color(h2(hex[1]) * 16 + h2(hex[2]), h2(hex[3]) * 16 + h2(hex[4]),
                         h2(hex[5]) * 16 + h2(hex[6]), alpha);
    }
    return sf::Color(136, 136, 136, alpha);
}

static float len(sf::Vector2f v) { return std::sqrt(v.x * v.x + v.y * v.y); }
static sf::Vector2f norm(sf::Vector2f v) { float l = len(v); return l > 0 ? sf::Vector2f(v.x / l, v.y / l) : sf::Vector2f(0, 0); }

void MapView::fit() {
    float minx = 1e9, miny = 1e9, maxx = -1e9, maxy = -1e9;
    for (const Stop& s : net_.stops) {
        minx = std::min(minx, (float)s.x); maxx = std::max(maxx, (float)s.x);
        miny = std::min(miny, (float)s.y); maxy = std::max(maxy, (float)s.y);
    }
    float bw = maxx - minx + 120, bh = maxy - miny + 120;
    zoom_ = std::min(rw_ / bw, rh_ / bh);
    float cx = (minx + maxx) / 2, cy = (miny + maxy) / 2;
    ox_ = rx_ + rw_ / 2 - cx * zoom_;
    oy_ = ry_ + rh_ / 2 - cy * zoom_;
}

void MapView::focus_route(const app::MapOverlay& ov) {
    if (ov.route.empty()) return;
    float minx = 1e9, miny = 1e9, maxx = -1e9, maxy = -1e9;
    for (const app::MapPoint& p : ov.route) {
        minx = std::min(minx, (float)p.x); maxx = std::max(maxx, (float)p.x);
        miny = std::min(miny, (float)p.y); maxy = std::max(maxy, (float)p.y);
    }
    float bw = maxx - minx + 200, bh = maxy - miny + 200;
    float z = std::min(rw_ / bw, rh_ / bh);
    zoom_ = std::max(0.5f, std::min(2.2f, z));
    float cx = (minx + maxx) / 2, cy = (miny + maxy) / 2;
    ox_ = rx_ + rw_ / 2 - cx * zoom_;
    oy_ = ry_ + rh_ / 2 - cy * zoom_;
}

void MapView::focus_leg(const app::MapOverlay& ov, int overlay_leg) {
    if (overlay_leg < 0 || overlay_leg >= static_cast<int>(ov.legs.size())) return;
    const app::OverlayLeg& leg = ov.legs[overlay_leg];
    std::vector<app::MapPoint> pts = leg.points;
    if (pts.size() < 2 && leg.has_from_to) { pts.push_back(leg.from); pts.push_back(leg.to); }
    if (pts.size() < 2) return;
    float minx = 1e9, miny = 1e9, maxx = -1e9, maxy = -1e9;
    for (const app::MapPoint& p : pts) {
        minx = std::min(minx, (float)p.x); maxx = std::max(maxx, (float)p.x);
        miny = std::min(miny, (float)p.y); maxy = std::max(maxy, (float)p.y);
    }
    const float dx = maxx - minx + 160.f;
    const float dy = maxy - miny + 160.f;
    zoom_ = std::max(0.3f, std::min(4.f, std::min(rw_ / dx, rh_ / dy)));
    ox_ = rx_ + rw_ / 2.f - (minx + maxx) / 2.f * zoom_;
    oy_ = ry_ + rh_ / 2.f - (miny + maxy) / 2.f * zoom_;
}

void MapView::draw_thick(sf::RenderTarget& t, sf::Vector2f a, sf::Vector2f b, float width, sf::Color c) {
    sf::Vector2f d = norm(b - a);
    sf::Vector2f n(-d.y, d.x);
    sf::Vector2f off = n * (width / 2);
    sf::VertexArray q(sf::Quads, 4);
    q[0].position = a + off; q[1].position = b + off; q[2].position = b - off; q[3].position = a - off;
    for (int i = 0; i < 4; ++i) q[i].color = c;
    t.draw(q);
    sf::CircleShape cap(width / 2);
    cap.setFillColor(c);
    cap.setOrigin(width / 2, width / 2);
    cap.setPosition(a); t.draw(cap);
    cap.setPosition(b); t.draw(cap);
}

void MapView::draw_polyline(sf::RenderTarget& t, const ds::DynamicArray<sf::Vector2f>& pts,
                            float width, sf::Color c, bool dashed) {
    if (pts.size() < 2) return;
    if (!dashed) {
        for (std::size_t i = 1; i < pts.size(); ++i) draw_thick(t, pts[i - 1], pts[i], width, c);
        return;
    }
    const float dash = 12.f, gap = 8.f, period = dash + gap;
    float carry = 0;
    for (std::size_t i = 1; i < pts.size(); ++i) {
        sf::Vector2f a = pts[i - 1], b = pts[i];
        float L = len(b - a);
        if (L < 0.01f) continue;
        sf::Vector2f d = norm(b - a);
        float pos = 0;
        while (pos < L) {
            float phase = std::fmod(carry + pos, period);
            float step = phase < dash ? dash - phase : period - phase;
            float end = std::min(pos + step, L);
            if (phase < dash) draw_thick(t, a + d * pos, a + d * end, width, c);
            pos = end;
        }
        carry = std::fmod(carry + L, period);
    }
}

void MapView::draw_route(sf::RenderTarget& t, const app::RouteResult& r, const GuiState& st) {
    auto line_color = [&](const std::string& id) {
        int li = net_.line_index(id);
        return li >= 0 ? hex_color(net_.lines[li].color) : sf::Color(245, 158, 11);
    };
    for (std::size_t li = 0; li < r.overlay.legs.size(); ++li) {
        const app::OverlayLeg& leg = r.overlay.legs[li];
        const bool selected = static_cast<int>(li) == st.selected_leg;
        ds::DynamicArray<sf::Vector2f> pts;
        for (const app::MapPoint& p : leg.points) pts.push_back(to_screen((float)p.x, (float)p.y));
        if (pts.size() >= 2) {
            sf::Color color = line_color(leg.line);
            draw_polyline(t, pts, selected ? 17.f : 13.f, sf::Color(color.r, color.g, color.b, 70));
            const float dash = 14.f, gap = 9.f, period = dash + gap;
            float carry = std::fmod(st.dash_offset, period);
            for (std::size_t i = 1; i < pts.size(); ++i) {
                sf::Vector2f a = pts[i - 1], b = pts[i];
                float L = len(b - a);
                if (L < 0.01f) continue;
                sf::Vector2f d = norm(b - a);
                float pos = 0;
                while (pos < L) {
                    float phase = std::fmod(carry + pos, period);
                    float step = phase < dash ? dash - phase : period - phase;
                    float end = std::min(pos + step, L);
                    if (phase < dash)
                        draw_thick(t, a + d * pos, a + d * end, selected ? 7.f : 5.f,
                                   sf::Color(color.r, color.g, color.b, 255));
                    pos = end;
                }
                carry = std::fmod(carry + L, period);
            }
        } else if (leg.transfer && leg.has_from_to && !r.overlay.geographic) {
            // Demo ağında aktarma aynı durakta modellenir; sıfır uzunluk çizilmez.
            sf::Vector2f a = to_screen((float)leg.from.x, (float)leg.from.y);
            sf::Vector2f b = to_screen((float)leg.to.x, (float)leg.to.y);
            if (len(b - a) > 1.f) {
                ds::DynamicArray<sf::Vector2f> seg{a, b};
                draw_polyline(t, seg, selected ? 6.f : 4.f, sf::Color(255, 168, 30, 230), true);
            }
        }
    }
    for (const app::MapPoint& p : r.overlay.transfers) {
        sf::Vector2f q = to_screen((float)p.x, (float)p.y);
        sf::CircleShape c(6.f, 4);
        c.setOrigin(6.f, 6.f); c.setPosition(q); c.setRotation(45.f);
        c.setFillColor(sf::Color(255, 168, 30));
        c.setOutlineColor(sf::Color::White); c.setOutlineThickness(1.5f);
        t.draw(c);
    }
}

ds::DynamicArray<int> MapView::stops_near(sf::Vector2f p, float radius) const {
    // Yarıçaptaki duraklar, en yakın önce (küçük n — insertion sort).
    ds::DynamicArray<int> out;
    ds::DynamicArray<float> dist;
    for (std::size_t i = 0; i < net_.stops.size(); ++i) {
        sf::Vector2f s = to_screen((float)net_.stops[i].x, (float)net_.stops[i].y);
        float d = len(s - p);
        if (d <= radius) { out.push_back(static_cast<int>(i)); dist.push_back(d); }
    }
    for (std::size_t i = 1; i < out.size(); ++i) {
        int key = out[i]; float kd = dist[i]; std::size_t j = i;
        while (j > 0 && dist[j - 1] > kd) { out[j] = out[j - 1]; dist[j] = dist[j - 1]; --j; }
        out[j] = key; dist[j] = kd;
    }
    return out;
}

int MapView::stop_at(sf::Vector2f p) const {
    auto near = stops_near(p);
    return near.empty() ? -1 : near[0];
}

float MapView::dist_to_segment(sf::Vector2f p, sf::Vector2f a, sf::Vector2f b) {
    sf::Vector2f ab = b - a;
    float L2 = ab.x * ab.x + ab.y * ab.y;
    if (L2 < 0.01f) return len(p - a);
    float t = std::max(0.f, std::min(1.f, ((p.x - a.x) * ab.x + (p.y - a.y) * ab.y) / L2));
    return len(p - (a + ab * t));
}

int MapView::leg_at(const app::MapOverlay& ov, sf::Vector2f p) const {
    int best = -1;
    float bd = 9.f;
    for (int li = 0; li < static_cast<int>(ov.legs.size()); ++li) {
        const app::OverlayLeg& leg = ov.legs[li];
        if (leg.transfer || leg.walk || leg.points.size() < 2) continue;
        sf::Vector2f prev = to_screen((float)leg.points.front().x, (float)leg.points.front().y);
        for (std::size_t i = 1; i < leg.points.size(); ++i) {
            const sf::Vector2f cur = to_screen((float)leg.points[i].x, (float)leg.points[i].y);
            const float d = dist_to_segment(p, prev, cur);
            if (d < bd) { bd = d; best = li; }
            prev = cur;
        }
    }
    return best;
}

int MapView::ride_at(sf::Vector2f p) const {
    int best = -1; float bd = 8.f;
    for (std::size_t r = 0; r < net_.rides.size(); ++r) {
        const RideEdge& re = net_.rides[r];
        sf::Vector2f a = to_screen((float)net_.stops[re.from_stop].x, (float)net_.stops[re.from_stop].y);
        sf::Vector2f b = to_screen((float)net_.stops[re.to_stop].x, (float)net_.stops[re.to_stop].y);
        float d = dist_to_segment(p, a, b);
        if (d < bd) { bd = d; best = (int)r; }
    }
    return best;
}

void MapView::open_card_for(int stop) {
    if (stop < 0 || stop >= static_cast<int>(net_.stops.size())) return;
    card_.open = true;
    card_.stop = stop;
    card_.candidates.clear();
    card_.pos = to_screen((float)net_.stops[stop].x, (float)net_.stops[stop].y);
}

MapAction MapView::handle_event(const sf::Event& e, GuiState& st) {
    MapAction act;
    constexpr float kDragThreshold = 6.f;  // px: altında kalırsa tıklama, üstünde sürükleme
    if (e.type == sf::Event::MouseMoved) {
        mouse_ = sf::Vector2f((float)e.mouseMove.x, (float)e.mouseMove.y);
        if (pressed_ && !dragging_ && len(mouse_ - press_pos_) > kDragThreshold) {
            dragging_ = true;  // eşik aşıldı: artık pan, tıklama değil
            hover_stop_ = hover_ride_ = -1;
        }
        if (dragging_) {
            ox_ = pan_offset_start_.x + (mouse_.x - press_pos_.x);
            oy_ = pan_offset_start_.y + (mouse_.y - press_pos_.y);
        }
        bool inside = mouse_.x >= rx_ && mouse_.x <= rx_ + rw_ && mouse_.y >= ry_ && mouse_.y <= ry_ + rh_;
        if (!dragging_) {
            hover_stop_ = inside ? stop_at(mouse_) : -1;
            hover_ride_ = (inside && hover_stop_ < 0) ? ride_at(mouse_) : -1;
        }
    } else if (e.type == sf::Event::MouseWheelScrolled) {
        sf::Vector2f m((float)e.mouseWheelScroll.x, (float)e.mouseWheelScroll.y);
        bool inside = m.x >= rx_ && m.x <= rx_ + rw_ && m.y >= ry_ && m.y <= ry_ + rh_;
        if (inside) {
            float factor = std::pow(1.12f, e.mouseWheelScroll.delta);
            float nz = std::max(0.3f, std::min(4.f, zoom_ * factor));
            sf::Vector2f world((m.x - ox_) / zoom_, (m.y - oy_) / zoom_);
            zoom_ = nz;
            ox_ = m.x - world.x * zoom_;
            oy_ = m.y - world.y * zoom_;
        }
    } else if (e.type == sf::Event::MouseButtonPressed) {
        sf::Vector2f m((float)e.mouseButton.x, (float)e.mouseButton.y);
        bool inside = m.x >= rx_ && m.x <= rx_ + rw_ && m.y >= ry_ && m.y <= ry_ + rh_;
        if (!inside) return act;
        if (e.mouseButton.button == sf::Mouse::Left) {
            // Basış anında hedefi kaydet; tıklama/sürükleme bırakışta ayrılır.
            // Haritaya tıklamak açık kartı kapatır (yeni kart bırakışta açılır).
            close_card();
            pressed_ = true;
            dragging_ = false;
            press_pos_ = m;
            pan_offset_start_ = sf::Vector2f(ox_, oy_);
            press_stop_ = stop_at(m);
            press_ride_ = ride_at(m);
        } else if (e.mouseButton.button == sf::Mouse::Right) {
            close_card();
            if (st.edit_mode && hover_ride_ >= 0) { act.type = MapAction::CycleCongestion; act.ride = hover_ride_; }
            else if (hover_stop_ >= 0) { act.type = MapAction::SetDest; act.stop = hover_stop_; }
        }
    } else if (e.type == sf::Event::MouseButtonReleased) {
        if (e.mouseButton.button == sf::Mouse::Left && pressed_) {
            if (!dragging_) {
                // Tıklama: basış anındaki hedef geçerli (sürükleme yok).
                if (st.edit_mode && press_ride_ >= 0) {
                    act.type = MapAction::ToggleSegment; act.ride = press_ride_;
                } else if (press_stop_ >= 0) {
                    // Seçim kartı: tek duraksa doğrudan, değilse aday listesi.
                    card_.open = true;
                    card_.pos = press_pos_;
                    card_.candidates = stops_near(press_pos_);
                    card_.stop = card_.candidates.size() == 1 ? card_.candidates[0] : -1;
                    if (card_.stop >= 0) card_.candidates.clear();
                } else if (const app::RouteResult* r = st.current()) {
                    // Haritadan rota bacağı seçimi (panel ile çift yönlü).
                    const int leg = leg_at(r->overlay, press_pos_);
                    if (leg >= 0) { act.type = MapAction::SelectLeg; act.leg = leg; }
                }
            }
            pressed_ = false;
            dragging_ = false;
            press_stop_ = press_ride_ = -1;
        }
    }
    return act;
}

void MapView::update(float dt, GuiState& st) {
    st.dash_offset += dt * 26.f;
    if (st.dash_offset > 1000.f) st.dash_offset = 0;
}

void MapView::draw(sf::RenderTarget& t, const GuiState& st) {
    // Zemin
    sf::RectangleShape bg(sf::Vector2f(rw_, rh_));
    bg.setPosition(rx_, ry_);
    bg.setFillColor(sf::Color(246, 248, 250));
    t.draw(bg);

    // Deniz + Boğaz + Haliç (dekoratif, dünya koordinatında).
    // Kara = zemin; deniz yalnızca Marmara (aşağı), Boğaz (dikey) ve Haliç.
    // Geniş aralıklar kullanılır ki zoom/pan'da deniz kenarda kesilmesin.
    sf::Color sea(214, 230, 242);
    {
        // Marmara: dünya y >= 655. Harita dikdörtgenine kırpılır (dev ekran-dışı
        // koordinatlardan kaçınmak için) — böylece her zoom/pan'da doğru çizilir.
        sf::Vector2f a = to_screen(-4000.f, 655.f), b = to_screen(4000.f, 4000.f);
        float left = std::max(a.x, rx_), top = std::max(a.y, ry_);
        float right = std::min(b.x, rx_ + rw_), bottom = std::min(b.y, ry_ + rh_);
        if (right > left && bottom > top) {
            sf::RectangleShape marmara(sf::Vector2f(right - left, bottom - top));
            marmara.setPosition(left, top);
            marmara.setFillColor(sea);
            t.draw(marmara);
        }
        // Boğaz: dikey şerit (x ≈ 772), yukarıdan Marmara'ya
        ds::DynamicArray<sf::Vector2f> strait;
        strait.push_back(to_screen(772.f, -2000.f));
        strait.push_back(to_screen(772.f, 660.f));
        draw_polyline(t, strait, 60.f * zoom_, sea);
        // Haliç
        ds::DynamicArray<sf::Vector2f> horn;
        horn.push_back(to_screen(762, 468)); horn.push_back(to_screen(660, 462)); horn.push_back(to_screen(552, 480));
        draw_polyline(t, horn, 24.f * zoom_, sea);
    }

    // Hatlar (önce kalın metrobüs, sonra raylılar, sonra vapurlar)
    const char* order[] = {"34", "M1A", "M2", "T1", "B1", "M4", "F1", "V1", "V2"};
    for (const char* lid : order) {
        int li = net_.line_index(lid);
        if (li < 0) continue;
        const Line& ln = net_.lines[li];
        ds::DynamicArray<sf::Vector2f> pts;
        for (int sid : ln.stop_ids) {
            const Stop& s = net_.stops[net_.stop_index_by_id(sid)];
            pts.push_back(to_screen((float)s.x, (float)s.y));
        }
        bool ferry = ln.mode == "vapur";
        float w = lid == std::string("34") ? 7.f : (ferry ? 3.f : 4.5f);
        draw_polyline(t, pts, w, hex_color(ln.color, ferry ? 230 : 240), ferry);
    }

    // Yoğunluk katmanı
    if (st.show_congestion) {
        for (std::size_t r = 0; r < net_.rides.size(); ++r) {
            int c = net_.congestion_of_ride((int)r);
            if (c <= 0) continue;
            const RideEdge& re = net_.rides[r];
            sf::Color heat = c == 1 ? sf::Color(250, 204, 21, 80) : c == 2 ? sf::Color(249, 115, 22, 95) : sf::Color(239, 68, 68, 110);
            draw_thick(t, to_screen((float)net_.stops[re.from_stop].x, (float)net_.stops[re.from_stop].y),
                       to_screen((float)net_.stops[re.to_stop].x, (float)net_.stops[re.to_stop].y), 9.f, heat);
        }
    }

    // Kapalı segmentler
    for (std::size_t r = 0; r < net_.rides.size(); ++r) {
        const RideEdge& re = net_.rides[r];
        if (!re.closed) continue;
        sf::Vector2f a = to_screen((float)net_.stops[re.from_stop].x, (float)net_.stops[re.from_stop].y);
        sf::Vector2f b = to_screen((float)net_.stops[re.to_stop].x, (float)net_.stops[re.to_stop].y);
        ds::DynamicArray<sf::Vector2f> seg{a, b};
        draw_polyline(t, seg, 7.f, sf::Color(220, 38, 38, 230), true);
        sf::Vector2f mid = (a + b) * 0.5f;
        sf::CircleShape badge(9.f);
        badge.setOrigin(9, 9); badge.setPosition(mid);
        badge.setFillColor(sf::Color(220, 38, 38));
        t.draw(badge);
        sf::Text x("X", font_, 11);
        x.setFillColor(sf::Color::White);
        x.setOrigin(x.getLocalBounds().width / 2, x.getLocalBounds().height / 2 + 2);
        x.setPosition(mid);
        t.draw(x);
    }

    // Rota vurgusu
    if (const app::RouteResult* r = st.current()) draw_route(t, *r, st);

    // Duraklar
    for (std::size_t i = 0; i < net_.stops.size(); ++i) {
        const Stop& s = net_.stops[i];
        sf::Vector2f p = to_screen((float)s.x, (float)s.y);
        bool transfer = net_.stop_lines[i].size() > 1;
        float rad = transfer ? 6.f : 4.f;
        sf::CircleShape c(rad);
        c.setOrigin(rad, rad); c.setPosition(p);
        c.setFillColor(sf::Color::White);
        c.setOutlineThickness(transfer ? 2.2f : 1.4f);
        c.setOutlineColor(transfer ? sf::Color(17, 24, 39) : sf::Color(75, 85, 99));
        t.draw(c);
        if ((int)i == hover_stop_ || ((int)i == card_.stop && card_.open)) {
            sf::CircleShape ring(rad + 4);
            ring.setOrigin(rad + 4, rad + 4); ring.setPosition(p);
            ring.setFillColor(sf::Color::Transparent);
            ring.setOutlineThickness(2);
            ring.setOutlineColor(sf::Color(245, 158, 11));
            t.draw(ring);
        }
    }

    // Etiketler: UTF-8 + çakışma önleme (öncelik: seçim > aktarma > diğer).
    // Seçili/hover etiketler her zaman; diğerleri yer varsa ve zoom yeterliyse.
    {
        struct Cand { int idx; float priority; sf::Vector2f pos; };
        ds::DynamicArray<Cand> cands;
        for (std::size_t i = 0; i < net_.stops.size(); ++i) {
            bool transfer = net_.stop_lines[i].size() > 1;
            bool sel = (int)i == st.origin || (int)i == st.dest || (int)i == hover_stop_;
            if (!transfer && !sel && !(st.show_labels && zoom_ > 0.85f)) continue;
            float priority = sel ? 3.f : (transfer ? 2.f : 1.f);
            sf::Vector2f p = to_screen((float)net_.stops[i].x, (float)net_.stops[i].y);
            cands.push_back(Cand{(int)i, priority, p});
        }
        // Önceliğe göre azalan sırala (küçük n — insertion sort).
        for (std::size_t i = 1; i < cands.size(); ++i) {
            Cand key = cands[i]; std::size_t j = i;
            while (j > 0 && cands[j - 1].priority < key.priority) { cands[j] = cands[j - 1]; --j; }
            cands[j] = key;
        }
        ds::DynamicArray<sf::FloatRect> placed;
        for (const Cand& c : cands) {
            const Stop& s = net_.stops[c.idx];
            sf::Text label(sf::String::fromUtf8(s.name.begin(), s.name.end()), font_, 11);
            label.setFillColor(sf::Color(31, 41, 55));
            label.setOutlineColor(sf::Color(246, 248, 250));
            label.setOutlineThickness(2.5f);
            label.setPosition(c.pos.x + 9, c.pos.y - 7);
            sf::FloatRect bb = label.getGlobalBounds();
            if (bb.left + bb.width < rx_ || bb.left > rx_ + rw_ ||
                bb.top + bb.height < ry_ || bb.top > ry_ + rh_) continue;
            bool sel = c.priority >= 3.f;
            if (!sel) {
                bool overlap = false;
                for (const sf::FloatRect& r : placed)
                    if (bb.intersects(r)) { overlap = true; break; }
                if (overlap) continue;
            }
            placed.push_back(bb);
            t.draw(label);
        }
    }

    // Başlangıç / varış pinleri
    auto pin = [&](int stop, sf::Color col) {
        if (stop < 0) return;
        sf::Vector2f p = to_screen((float)net_.stops[stop].x, (float)net_.stops[stop].y);
        sf::CircleShape c(8.f);
        c.setOrigin(8, 8); c.setPosition(p);
        c.setFillColor(col);
        c.setOutlineThickness(2.5f);
        c.setOutlineColor(sf::Color::White);
        t.draw(c);
    };
    pin(st.origin, sf::Color(34, 197, 94));
    pin(st.dest, sf::Color(239, 68, 68));
}

} // namespace rotaist::gui
