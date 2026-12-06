// ============================================================================
// RotaİST — gui/main_gui.cpp
// TEK ana GUI: tek pencere, tek ImGui bağlamı, tek olay döngüsü, tek GuiState.
// Demo (46 durak / 9 hat) ve gerçek MVP aynı RouteProvider sözleşmesi ve
// aynı RouteResult modeli üzerinden çalışır.
//
// Çalıştırma:
//   rotaist-gui                 → gerçek MVP (veri geçerliyse), OSM harita
//   rotaist-gui --real          → gerçek MVP
//   rotaist-gui --demo          → akademik demo ağı + Levent→Kadıköy örneği
//   rotaist-gui --real --demo   → gerçek MVP + Esenler→Göztepe örneği
//   rotaist-gui --schematic     → demo/şematik görünüm (demo verisi gerekir)
//   --offline / --tile-url / --tile-cache / --screenshot / --frames ...
// ============================================================================
#include "map_view.hpp"
#include "unified_map.hpp"
#include "real_gui.hpp"
#include "map/osm_map.hpp"
#include "nlohmann/json.hpp"
#include "../io/loader.hpp"
#include "../service/planner.hpp"
#include "../service/editor.hpp"
#include "../service/batch.hpp"
#include "../service/search.hpp"
#include "../app/demo_provider.hpp"
#include "../app/transit_provider.hpp"
#include "../core/types.hpp"
#include "imgui.h"
#include "imgui_internal.h"
#include "imgui-SFML.h"
#include <SFML/Graphics.hpp>
#include <algorithm>
#include <cmath>
#include <cstdio>
#include <cstring>
#include <fstream>
#include <iostream>
#include <memory>
#include <string>
#include <vector>

using namespace rotaist;
using namespace rotaist::gui;

namespace {

const float kPanelW = 420.f;
const float kBottomH = 56.f;

std::string find_asset(const std::string& name) {
    for (const char* prefix : {"assets/", "../assets/", "../../assets/", "/usr/share/fonts/truetype/dejavu/"}) {
        std::string p = std::string(prefix) + name;
        if (std::ifstream(p).good()) return p;
    }
    return "assets/" + name;
}

void setup_theme() {
    ImGuiStyle& s = ImGui::GetStyle();
    s.WindowRounding = 0; s.FrameRounding = 8; s.GrabRounding = 6;
    s.ChildRounding = 8; s.PopupRounding = 8; s.ScrollbarRounding = 8;
    s.FramePadding = {10, 6}; s.ItemSpacing = {8, 8}; s.WindowPadding = {16, 14};
    ImVec4* c = s.Colors;
    c[ImGuiCol_WindowBg]        = ImVec4(0.078f, 0.106f, 0.141f, 1.f);
    c[ImGuiCol_ChildBg]         = ImVec4(0.051f, 0.075f, 0.098f, 1.f);
    c[ImGuiCol_PopupBg]         = ImVec4(0.078f, 0.106f, 0.141f, 1.f);
    c[ImGuiCol_Border]          = ImVec4(0.165f, 0.212f, 0.275f, 1.f);
    c[ImGuiCol_FrameBg]         = ImVec4(0.051f, 0.075f, 0.098f, 1.f);
    c[ImGuiCol_FrameBgHovered]  = ImVec4(0.110f, 0.145f, 0.190f, 1.f);
    c[ImGuiCol_FrameBgActive]   = ImVec4(0.130f, 0.170f, 0.220f, 1.f);
    c[ImGuiCol_TitleBg]         = ImVec4(0.063f, 0.086f, 0.118f, 1.f);
    c[ImGuiCol_TitleBgActive]   = ImVec4(0.063f, 0.086f, 0.118f, 1.f);
    c[ImGuiCol_Button]          = ImVec4(0.110f, 0.145f, 0.190f, 1.f);
    c[ImGuiCol_ButtonHovered]   = ImVec4(0.160f, 0.205f, 0.265f, 1.f);
    c[ImGuiCol_ButtonActive]    = ImVec4(0.200f, 0.250f, 0.320f, 1.f);
    c[ImGuiCol_SliderGrab]      = ImVec4(0.961f, 0.620f, 0.043f, 1.f);
    c[ImGuiCol_SliderGrabActive]= ImVec4(1.f, 0.720f, 0.150f, 1.f);
    c[ImGuiCol_CheckMark]       = ImVec4(0.961f, 0.620f, 0.043f, 1.f);
    c[ImGuiCol_Text]            = ImVec4(0.886f, 0.910f, 0.941f, 1.f);
    c[ImGuiCol_TextDisabled]    = ImVec4(0.545f, 0.596f, 0.659f, 1.f);
    c[ImGuiCol_Separator]       = ImVec4(0.165f, 0.212f, 0.275f, 1.f);
    c[ImGuiCol_Header]          = ImVec4(0.961f, 0.620f, 0.043f, 1.f);
    c[ImGuiCol_HeaderHovered]   = ImVec4(0.180f, 0.230f, 0.300f, 1.f);
    c[ImGuiCol_HeaderActive]    = ImVec4(0.961f, 0.620f, 0.043f, 1.f);
}

ImVec4 line_color_im(const Network& net, const std::string& id) {
    int li = net.line_index(id);
    if (li >= 0) {
        const std::string& hex = net.lines[li].color;
        if (hex.size() == 7 && hex[0] == '#') {
            auto h2 = [](char c) { return c <= '9' ? c - '0' : (c | 32) - 'a' + 10; };
            return ImVec4((h2(hex[1]) * 16 + h2(hex[2])) / 255.f,
                          (h2(hex[3]) * 16 + h2(hex[4])) / 255.f,
                          (h2(hex[5]) * 16 + h2(hex[6])) / 255.f, 1.f);
        }
    }
    if (id == "M1B" || id == "M1A") return ImVec4(0.90f, 0.19f, 0.20f, 1.f);
    if (id == "M4") return ImVec4(0.91f, 0.18f, 0.47f, 1.f);
    if (id == "M7") return ImVec4(0.47f, 0.25f, 0.75f, 1.f);
    if (id == "B1") return ImVec4(0.00f, 0.47f, 0.71f, 1.f);
    return ImVec4(0.70f, 0.72f, 0.75f, 1.f);
}

std::string fmt1(double v) {
    char buf[32];
    if (std::abs(v - std::lround(v)) < 0.05) std::snprintf(buf, sizeof(buf), "%ld", std::lround(v));
    else std::snprintf(buf, sizeof(buf), "%.1f", v);
    return buf;
}

double known_total_time(const app::RouteResult& r) {
    double total = 0;
    for (const app::RouteLeg& leg : r.legs)
        if (leg.time_known) total += leg.time_min;
    return total;
}

std::string join(const std::vector<std::string>& items, const char* sep) {
    std::string out;
    for (const std::string& s : items) {
        if (!out.empty()) out += sep;
        out += s;
    }
    return out;
}

std::string place_lines(const app::PlaceInfo& p) {
    if (!p.lines.empty()) return join(p.lines, ", ");
    return p.line;
}

struct SearchField {
    char buf[256] = "";
    bool open = false;
    int highlight = 0;
    std::vector<app::SearchHit> hits;
    ImVec2 input_min{0, 0}, input_max{0, 0};
    ImVec2 popup_min{0, 0}, popup_max{0, 0};
};

float suggestion_row_height() { return ImGui::GetTextLineHeightWithSpacing() + 8.f; }

} // namespace

int main(int argc, char** argv) {
    std::string data = "data", screenshot;
    int frames = 0, win_w = 1280, win_h = 800;
    bool want_demo = false, want_real = false, schematic = false;
    bool headless = false, demo_card = false;
    std::string demo_typing;
    TileConfig tile_config;
    try {
        std::ifstream f("data/map_config.json");
        if (f) {
            nlohmann::json j; f >> j;
            tile_config.url = j.value("tile_url", tile_config.url);
            tile_config.user_agent = j.value("user_agent", tile_config.user_agent);
            tile_config.cache_dir = j.value("cache_dir", tile_config.cache_dir);
        }
    } catch (const std::exception& e) {
        std::cerr << "Harita yapılandırması: " << e.what() << "\n";
        return 1;
    }

    for (int i = 1; i < argc; ++i) {
        std::string a = argv[i];
        auto next = [&]() -> std::string { return i + 1 < argc ? argv[++i] : ""; };
        if (a == "--data") data = next();
        else if (a == "--screenshot") { screenshot = next(); headless = true; }
        else if (a == "--frames") frames = std::stoi(next());
        else if (a == "--width") win_w = std::stoi(next());
        else if (a == "--height") win_h = std::stoi(next());
        else if (a == "--demo") want_demo = true;
        else if (a == "--real") want_real = true;
        else if (a == "--schematic") { schematic = true; want_demo = true; }
        else if (a == "--demo-card") demo_card = true;
        else if (a == "--demo-typing" && i + 1 < argc) demo_typing = std::string(argv[++i]);
        else if (a == "--headless") headless = true;
        else if (a == "--offline") tile_config.offline = true;
        else if (a == "--tile-url") tile_config.url = next();
        else if (a == "--tile-cache") tile_config.cache_dir = next();
        else if (a == "--allow-local-http") tile_config.allow_insecure_localhost = true;
    }

    // ---- Veri profilleri: ikisi de yüklenebilir; seçim kullanıcıya aittir. ----
    Network net;
    bool demo_ready = false;
    try {
        net = io::load_network(data);
        demo_ready = !net.stops.empty();
    } catch (const std::exception& e) {
        std::cerr << "Demo ağı yüklenemedi: " << e.what() << "\n";
    }
    std::unique_ptr<app::DemoRouteProvider> demo;
    if (demo_ready) demo = std::make_unique<app::DemoRouteProvider>(net);

    transit::TransitGraph graph;
    std::string real_error;
    bool real_ready = false;
    try {
        graph = transit::TransitGraph::load(data + "/transit");
        real_ready = !graph.stations.empty();
    } catch (const std::exception& e) {
        real_error = e.what();
    }
    std::unique_ptr<app::TransitRouteProvider> real;
    if (real_ready) real = std::make_unique<app::TransitRouteProvider>(graph);

    if (!demo && !real) {
        std::cerr << "Ne demo ne gerçek MVP verisi yüklendi. Son hata: " << real_error << "\n";
        return 1;
    }

    app::Profile initial = real ? app::Profile::Real : app::Profile::Demo;
    if (want_demo && demo) initial = app::Profile::Demo;
    if (want_real && real) initial = app::Profile::Real;
    if (want_real && !real)
        std::cerr << "Gerçek MVP verisi yüklenemedi; demo profiline geçiliyor. " << real_error << "\n";

    sf::RenderWindow window(sf::VideoMode(win_w, win_h), "RotaİST — Kent İçi Rota ve Hat Planlayıcı",
                            sf::Style::Titlebar | sf::Style::Close | sf::Style::Resize);
    window.setFramerateLimit(60);
    if (!ImGui::SFML::Init(window)) { std::cerr << "ImGui başlatılamadı\n"; return 1; }
    if (headless) ImGui::GetIO().ConfigFlags |= ImGuiConfigFlags_NoMouseCursorChange;

    static const ImWchar ranges[] = {
        0x0020, 0x00FF, 0x0100, 0x017F, 0x2000, 0x206F,
        0x2190, 0x21FF, 0x25A0, 0x25FF, 0x2700, 0x27BF, 0
    };
    ImGuiIO& imgui_io = ImGui::GetIO();
    imgui_io.ConfigFlags &= ~ImGuiConfigFlags_NavEnableKeyboard;
    imgui_io.Fonts->Clear();
    ImFont* font_main = imgui_io.Fonts->AddFontFromFileTTF(find_asset("DejaVuSans.ttf").c_str(), 15.f, nullptr, ranges);
    ImFont* font_big = imgui_io.Fonts->AddFontFromFileTTF(find_asset("DejaVuSans-Bold.ttf").c_str(), 26.f, nullptr, ranges);
    ImFont* font_title = imgui_io.Fonts->AddFontFromFileTTF(find_asset("DejaVuSans-Bold.ttf").c_str(), 17.f, nullptr, ranges);
    if (!font_main) { std::cerr << "Font yüklenemedi\n"; return 1; }
    if (!ImGui::SFML::UpdateFontTexture()) { std::cerr << "Font dokusu güncellenemedi\n"; return 1; }
    setup_theme();

    sf::Font sf_font;
    if (!sf_font.loadFromFile(find_asset("DejaVuSans.ttf"))) { std::cerr << "SFML font yüklenemedi\n"; return 1; }

    GuiState st;
    st.profile = initial;
    st.mode = initial == app::Profile::Real ? QueryMode::FewestStops : QueryMode::Fast;
    app::RouteProvider* provider = initial == app::Profile::Real ? static_cast<app::RouteProvider*>(real.get())
                                                                 : static_cast<app::RouteProvider*>(demo.get());

    MapView schematic_map(net, sf_font);
    OsmMap osm(tile_config, sf_font);
    UnifiedMap umap(schematic_map, osm);
    umap.set_style(initial == app::Profile::Real ? MapStyle::Osm : MapStyle::Schematic);

    // OSM ağ katmanı: yalnız doğrulanmış gerçek MVP kenarları.
    std::vector<OsmStation> osm_stations;
    std::vector<OsmLine> osm_lines;
    if (real) {
        for (std::size_t i = 0; i < graph.stations.size(); ++i) {
            const transit::Station& s = graph.stations[i];
            osm_stations.push_back(OsmStation{static_cast<int>(i), s.id, s.name, s.line,
                                              geo::world_from_wgs84(s.point)});
        }
        for (const transit::Edge& e : graph.edges) {
            if (e.kind != "ride" || e.shape.size() < 2) continue;
            OsmLine line;
            line.id = e.line;
            line.mode = graph.stations[e.from].mode;
            for (const geo::GeoPoint& p : e.shape) line.points.push_back(geo::world_from_wgs84(p));
            osm_lines.push_back(std::move(line));
        }
        osm.set_network(std::move(osm_stations), std::move(osm_lines));
    }

    NetworkEditor ed(net);
    StopSearchService demo_search(net);
    SearchField from_field, to_field;
    int focus_request = 0;
    float itinerary_height = 220.f;
    bool itinerary_expanded = true;

    auto recompute = [&](bool focus) {
        const std::string blocker = st.compute_blocker();
        if (!blocker.empty()) { st.toast(blocker, true); return; }
        if (!provider->ready()) { st.toast(provider->error(), true); return; }
        if (!provider->supports_mode(st.mode)) {
            st.toast("Bu profil bu rota modunu desteklemiyor.", true);
            return;
        }
        if (st.profile == app::Profile::Demo) {
            net.set_hour(st.hour);
            net.config.balanced = Weights{st.alpha, st.beta, st.gamma};
        }
        app::RouteOptions options;
        options.mode = st.mode;
        options.depart = (st.profile == app::Profile::Demo && st.timed)
                             ? (st.hour >= 0 ? st.hour : 480)
                             : -1;
        options.weights = Weights{st.alpha, st.beta, st.gamma};
        options.alternatives = 3;
        st.routes = provider->routes(st.origin, st.dest, options);
        st.has_result = true;
        st.result_stale = false;
        st.selected_route = 0;
        st.selected_leg = -1;
        if (st.profile == app::Profile::Demo) {
            if (st.origin >= 0 && st.origin < static_cast<int>(net.stops.size()))
                net.name_trie.record_usage(net.stops[st.origin].name);
            if (st.dest >= 0 && st.dest < static_cast<int>(net.stops.size()))
                net.name_trie.record_usage(net.stops[st.dest].name);
        }
        const app::RouteResult* r = st.current();
        if (r && r->found) {
            umap.set_current(r);
            umap.set_overlay(r->overlay);
            umap.set_selected_leg(-1);
            if (focus) umap.focus_route(r->overlay);
        } else {
            umap.clear_overlay();
        }
    };

    auto pick = [&](SearchField& f, int place, bool is_origin) {
        if (place < 0 || place >= provider->place_count()) return;
        const app::PlaceInfo p = provider->place(place);
        std::snprintf(f.buf, sizeof(f.buf), "%s", p.name.c_str());
        if (is_origin) st.select_origin(place, p.name);
        else st.select_dest(place, p.name);
        if (st.profile == app::Profile::Demo) net.name_trie.record_usage(p.name);
        f.open = false;
        ImGui::ClearActiveID();
    };

    auto reset_fields = [&]() {
        from_field = SearchField{};
        to_field = SearchField{};
        focus_request = 0;
    };

    auto apply_profile = [&](app::Profile p) {
        if (p == st.profile) return;
        if (p == app::Profile::Real && !real) { st.toast("Gerçek MVP verisi yüklenemedi.", true); return; }
        if (p == app::Profile::Demo && !demo) { st.toast("Demo ağı yüklenemedi.", true); return; }
        st.switch_profile(p);
        provider = p == app::Profile::Real ? static_cast<app::RouteProvider*>(real.get())
                                           : static_cast<app::RouteProvider*>(demo.get());
        reset_fields();
        umap.close_card();
        umap.clear_overlay();
        umap.set_style(p == app::Profile::Real ? MapStyle::Osm : MapStyle::Schematic);
        if (p == app::Profile::Real) osm.reset();
        else schematic_map.fit();
        st.toast(std::string("Profil: ") + app::profile_label(p));
    };

    auto select_route = [&](int index) {
        if (index < 0 || index >= static_cast<int>(st.routes.size())) return;
        st.selected_route = index;
        st.selected_leg = -1;
        const app::RouteResult* r = st.current();
        if (r && r->found) {
            umap.set_current(r);
            umap.set_overlay(r->overlay);
            umap.set_selected_leg(-1);
            umap.focus_route(r->overlay);
        }
    };

    // ---- Başlangıç örnekleri ----
    if (initial == app::Profile::Real && want_real && want_demo) {
        const int f = graph.find_id("M1B:910860019");
        const int t = graph.find_id("M4:7706814160");
        if (f >= 0 && t >= 0) {
            const app::PlaceInfo pf = provider->place(f), pt = provider->place(t);
            st.select_origin(f, pf.name);
            st.select_dest(t, pt.name);
            std::snprintf(from_field.buf, sizeof(from_field.buf), "%s", pf.name.c_str());
            std::snprintf(to_field.buf, sizeof(to_field.buf), "%s", pt.name.c_str());
            recompute(true);
            st.toast("Gerçek MVP örneği: Esenler → Göztepe");
        }
    } else if (initial == app::Profile::Demo && (want_demo || schematic)) {
        int f = demo_search.resolve_exact("Levent");
        int t = demo_search.resolve_exact("Kadıköy");
        if (f >= 0 && t >= 0) {
            const app::PlaceInfo pf = provider->place(f), pt = provider->place(t);
            st.select_origin(f, pf.name);
            st.select_dest(t, pt.name);
            std::snprintf(from_field.buf, sizeof(from_field.buf), "%s", pf.name.c_str());
            std::snprintf(to_field.buf, sizeof(to_field.buf), "%s", pt.name.c_str());
            st.hour = 8 * 60;
            recompute(true);
            st.toast("Demo: Levent → Kadıköy, 08:00 yoğunluk profili");
        }
    }
    if (!demo_typing.empty() && demo) {
        std::snprintf(from_field.buf, sizeof(from_field.buf), "%s", demo_typing.c_str());
        st.edit_origin_text(from_field.buf);
        from_field.hits = provider->search(from_field.buf, 10);
        from_field.highlight = 0;
        from_field.open = true;
        focus_request = 1;
        schematic_map.close_card();
    }
    if (demo_card && demo) {
        int s = demo_search.resolve_exact("Kadıköy");
        if (s >= 0) schematic_map.open_card_for(s);
    }

    float map_height = std::max(1.f, (float)win_h - kBottomH - itinerary_height);
    float map_width = std::max(1.f, (float)win_w - kPanelW);
    umap.set_rect(0, 0, map_width, map_height);
    if (initial == app::Profile::Real) osm.reset(); else schematic_map.fit();

    sf::Clock clock;
    int frame = 0;
    bool running = true;
    while (running && window.isOpen()) {
        sf::Time delta = clock.restart();
        sf::Event e;
        while (window.pollEvent(e)) {
            if (e.type == sf::Event::KeyPressed && e.key.code == sf::Keyboard::Escape &&
                (from_field.open || to_field.open)) {
                from_field.open = to_field.open = false;
                continue;
            }
            if (e.type == sf::Event::KeyPressed && ImGui::GetIO().WantTextInput) {
                SearchField* f = from_field.open ? &from_field : (to_field.open ? &to_field : nullptr);
                if (f && !f->hits.empty()) {
                    const int n = static_cast<int>(f->hits.size());
                    if (e.key.code == sf::Keyboard::Up) { f->highlight = (f->highlight + n - 1) % n; continue; }
                    if (e.key.code == sf::Keyboard::Down) { f->highlight = (f->highlight + 1) % n; continue; }
                    if (e.key.code == sf::Keyboard::Return) {
                        pick(*f, f->hits[f->highlight].place, f == &from_field);
                        continue;
                    }
                }
            }
            ImGui::SFML::ProcessEvent(window, e);
            if (e.type == sf::Event::Resized) {
                win_w = static_cast<int>(e.size.width);
                win_h = static_cast<int>(e.size.height);
                window.setView(sf::View(sf::FloatRect(0.f, 0.f, (float)win_w, (float)win_h)));
            }
            if (e.type == sf::Event::Closed) running = false;
            if (e.type == sf::Event::KeyPressed) {
                const bool text_active = ImGui::GetIO().WantTextInput;
                const bool popup_open = from_field.open || to_field.open || umap.has_card();
                if (st.profile == app::Profile::Demo && e.key.control && e.key.code == sf::Keyboard::Z) {
                    if (!text_active && ed.undo()) { st.toast("Geri alındı."); if (st.has_result) recompute(false); }
                } else if (st.profile == app::Profile::Demo && e.key.control && e.key.code == sf::Keyboard::Y) {
                    if (!text_active && ed.redo()) { st.toast("İleri alındı."); if (st.has_result) recompute(false); }
                } else if (e.key.code == sf::Keyboard::Escape) {
                    if (!popup_open) st.edit_mode = false;
                }
            }
            if (!ImGui::GetIO().WantCaptureMouse || e.type == sf::Event::MouseButtonReleased ||
                e.type == sf::Event::LostFocus) {
                const MapAction act = umap.handle_event(e, st);
                if (act.type == MapAction::SetOrigin) {
                    if (act.stop >= 0 && act.stop < provider->place_count()) {
                        const app::PlaceInfo p = provider->place(act.stop);
                        st.select_origin(act.stop, p.name);
                        std::snprintf(from_field.buf, sizeof(from_field.buf), "%s", p.name.c_str());
                    }
                } else if (act.type == MapAction::SetDest) {
                    if (act.stop >= 0 && act.stop < provider->place_count()) {
                        const app::PlaceInfo p = provider->place(act.stop);
                        st.select_dest(act.stop, p.name);
                        std::snprintf(to_field.buf, sizeof(to_field.buf), "%s", p.name.c_str());
                    }
                } else if (act.type == MapAction::ToggleSegment && st.profile == app::Profile::Demo) {
                    const RideEdge& re = net.rides[act.ride];
                    const std::string lid = net.lines[re.line].id;
                    const std::string a = net.stops[re.from_stop].name, b = net.stops[re.to_stop].name;
                    try {
                        const std::string w = re.closed ? ed.reopen_segment(lid, a, b)
                                                        : ed.close_segment(lid, a, b);
                        st.toast(re.closed ? "Segment açıldı: " + lid + " " + a + "–" + b
                                           : "Segment kapatıldı: " + lid + " " + a + "–" + b + " (Ctrl+Z geri alır)");
                        if (!w.empty()) st.toast(w, true);
                        if (st.has_result) recompute(false);
                    } catch (const std::exception& ex) { st.toast(ex.what(), true); }
                } else if (act.type == MapAction::CycleCongestion && st.profile == app::Profile::Demo) {
                    const RideEdge& re = net.rides[act.ride];
                    const int cur = re.congestion_override;
                    const int nxt = cur >= 3 ? -1 : cur + 1;
                    try {
                        ed.set_segment_congestion(net.lines[re.line].id, net.stops[re.from_stop].name,
                                                  net.stops[re.to_stop].name, nxt);
                        st.toast("Yoğunluk: " + net.lines[re.line].id + " segment → " +
                                 (nxt < 0 ? "otomatik" : std::to_string(nxt)));
                        if (st.has_result) recompute(false);
                    } catch (const std::exception& ex) { st.toast(ex.what(), true); }
                } else if (act.type == MapAction::OpenStation) {
                    st.pending_place = act.stop;
                }
            }
        }

        ImGui::SFML::Update(window, delta);
        const float panel_height = itinerary_expanded
                                       ? std::min(itinerary_height, std::max(80.f, (float)win_h - kBottomH - 180.f))
                                       : 66.f;
        map_height = std::max(1.f, (float)win_h - kBottomH - panel_height);
        map_width = std::max(1.f, (float)win_w - kPanelW);
        umap.set_rect(0, 0, map_width, map_height);
        umap.update(delta.asSeconds(), st);
        for (std::size_t i = 0; i < st.toasts.size();) {
            st.toasts[i].ttl -= delta.asSeconds();
            if (st.toasts[i].ttl <= 0) {
                for (std::size_t j = i + 1; j < st.toasts.size(); ++j) st.toasts[j - 1] = st.toasts[j];
                st.toasts.pop_back();
            } else ++i;
        }

        // ---- Harita ----
        window.clear(sf::Color(15, 20, 27));
        umap.draw(window, st);

        ImGui::SetNextWindowPos(ImVec2(12, 12), ImGuiCond_Always);
        ImGui::SetNextWindowBgAlpha(0.95f);
        ImGui::SetNextWindowSizeConstraints(ImVec2(50, 0), ImVec2(std::max(50.f, map_width - 24.f), 170.f));
        ImGui::Begin("##mapinfo", nullptr, ImGuiWindowFlags_NoDecoration | ImGuiWindowFlags_AlwaysAutoResize |
                     ImGuiWindowFlags_NoSavedSettings | ImGuiWindowFlags_NoFocusOnAppearing | ImGuiWindowFlags_NoNav);
        ImGui::Text("%s", app::profile_label(st.profile));
        ImGui::PushTextWrapPos(std::max(30.f, map_width - 56.f));
        ImGui::TextDisabled("%s", provider->scope_note().c_str());
        if (st.profile == app::Profile::Real)
            ImGui::TextDisabled("%s · z%.1f", umap.status().c_str(), umap.zoom());
        else
            ImGui::TextDisabled("Şematik · %zu durak · %zu hat", net.stops.size(), net.lines.size());
        ImGui::PopTextWrapPos();
        ImGui::End();

        ImGui::SetNextWindowPos(ImVec2(12, 118), ImGuiCond_Always);
        ImGui::SetNextWindowBgAlpha(0.85f);
        ImGui::Begin("##zoom", nullptr, ImGuiWindowFlags_NoDecoration | ImGuiWindowFlags_AlwaysAutoResize |
                     ImGuiWindowFlags_NoSavedSettings | ImGuiWindowFlags_NoFocusOnAppearing | ImGuiWindowFlags_NoNav);
        if (ImGui::Button("+")) {
            sf::Event ev{}; ev.type = sf::Event::MouseWheelScrolled; ev.mouseWheelScroll.delta = 2;
            ev.mouseWheelScroll.x = (int)(map_width / 2); ev.mouseWheelScroll.y = (int)(map_height / 2);
            umap.handle_event(ev, st);
        }
        ImGui::SameLine();
        if (ImGui::Button("-")) {
            sf::Event ev{}; ev.type = sf::Event::MouseWheelScrolled; ev.mouseWheelScroll.delta = -2;
            ev.mouseWheelScroll.x = (int)(map_width / 2); ev.mouseWheelScroll.y = (int)(map_height / 2);
            umap.handle_event(ev, st);
        }
        ImGui::SameLine();
        if (ImGui::Button("Sığdır")) {
            const app::RouteResult* r = st.current();
            if (r && r->found) umap.focus_route(r->overlay);
            else umap.fit();
        }
        if (st.profile == app::Profile::Real) {
            ImGui::Checkbox("İstasyonlar", &osm.markers);
            ImGui::Checkbox("Ağ çizgileri", &osm.show_network);
        }
        ImGui::End();

        // ---- Sağ panel ----
        ImGui::SetNextWindowPos(ImVec2(win_w - kPanelW, 0), ImGuiCond_Always);
        ImGui::SetNextWindowSize(ImVec2(kPanelW, map_height), ImGuiCond_Always);
        ImGui::Begin("Rota Planla", nullptr, ImGuiWindowFlags_NoTitleBar | ImGuiWindowFlags_NoCollapse |
                     ImGuiWindowFlags_NoResize | ImGuiWindowFlags_NoMove | ImGuiWindowFlags_NoSavedSettings |
                     ImGuiWindowFlags_NoBringToFrontOnFocus);

        ImGui::PushFont(font_title);
        ImGui::Text("Rota Planla");
        ImGui::PopFont();

        const float half = (ImGui::GetContentRegionAvail().x - 4.f) / 2.f;
        const bool real_active = st.profile == app::Profile::Real;
        if (real_active) ImGui::PushStyleColor(ImGuiCol_Button, ImVec4(0.961f, 0.620f, 0.043f, 1.f));
        if (ImGui::Button("Gerçek MVP", ImVec2(half, 30)) && real) apply_profile(app::Profile::Real);
        if (real_active) ImGui::PopStyleColor();
        ImGui::SameLine();
        if (!real_active) ImGui::PushStyleColor(ImGuiCol_Button, ImVec4(0.961f, 0.620f, 0.043f, 1.f));
        if (ImGui::Button("Demo ağı", ImVec2(half, 30)) && demo) apply_profile(app::Profile::Demo);
        if (!real_active) ImGui::PopStyleColor();
        ImGui::Spacing();

        // Ortak arama alanları: aktif sağlayıcının yer indeksleri kullanılır.
        auto draw_field = [&](SearchField& f, const char* label, bool is_origin) {
            ImGui::PushID(label);
            ImGui::TextDisabled("%s", label);
            if (focus_request == (is_origin ? 1 : 2)) {
                ImGui::SetKeyboardFocusHere();
                focus_request = 0;
            }
            ImGui::SetNextItemWidth(-38.f);
            bool changed = ImGui::InputText((std::string("##") + label).c_str(), f.buf, sizeof(f.buf));
            f.input_min = ImGui::GetItemRectMin();
            f.input_max = ImGui::GetItemRectMax();
            const bool active = ImGui::IsItemActive();
            ImGui::SameLine();
            if (ImGui::SmallButton("✕")) { f.buf[0] = '\0'; changed = true; }
            if (changed) {
                if (is_origin) st.edit_origin_text(f.buf); else st.edit_dest_text(f.buf);
                f.hits = provider->search(f.buf, 10);
                f.highlight = 0;
                f.open = f.buf[0] != '\0' && active;
                if (f.open) (is_origin ? to_field : from_field).open = false;
            }
            if (active) {
                if (ImGui::IsKeyPressed(ImGuiKey_Tab)) focus_request = is_origin ? 2 : 1;
                if (f.open) {
                    if (ImGui::IsKeyPressed(ImGuiKey_UpArrow) && !f.hits.empty())
                        f.highlight = (f.highlight - 1 + (int)f.hits.size()) % (int)f.hits.size();
                    else if (ImGui::IsKeyPressed(ImGuiKey_DownArrow) && !f.hits.empty())
                        f.highlight = (f.highlight + 1) % (int)f.hits.size();
                    else if (ImGui::IsKeyPressed(ImGuiKey_Enter) || ImGui::IsKeyPressed(ImGuiKey_KeypadEnter)) {
                        if (!f.hits.empty()) pick(f, f.hits[f.highlight].place, is_origin);
                        else if (st.can_compute()) recompute(true);
                    } else if (ImGui::IsKeyPressed(ImGuiKey_Escape)) {
                        f.open = false;
                    }
                } else if (ImGui::IsKeyPressed(ImGuiKey_Enter) || ImGui::IsKeyPressed(ImGuiKey_KeypadEnter)) {
                    if (st.can_compute()) recompute(true);
                }
            }
            const int sel = is_origin ? st.origin : st.dest;
            if (sel >= 0 && sel < provider->place_count()) {
                const app::PlaceInfo p = provider->place(sel);
                ImGui::TextColored(ImVec4(0.13f, 0.78f, 0.37f, 1.f), "✓ %s", p.name.c_str());
                ImGui::SameLine();
                ImGui::TextDisabled("· %s · %s", p.district.c_str(), place_lines(p).c_str());
            } else if (f.buf[0] != '\0') {
                ImGui::TextDisabled("Seçim yok — listeden seçin (↑↓ + Enter)");
            }
            ImGui::PopID();
        };

        draw_field(from_field, "NEREDEN", true);
        if (ImGui::Button("⇅ Başlangıç ⇄ Varış")) {
            st.swap_selection();
            std::snprintf(from_field.buf, sizeof(from_field.buf), "%s", st.from_text.c_str());
            std::snprintf(to_field.buf, sizeof(to_field.buf), "%s", st.to_text.c_str());
            from_field.open = to_field.open = false;
        }
        draw_field(to_field, "NEREYE", false);
        ImGui::Spacing();

        if (st.profile == app::Profile::Real) {
            if (real) {
                const RealPanelAction action = draw_real_profile_panel(st, *real);
                if (action.compute) recompute(true);
            } else {
                ImGui::TextColored(ImVec4(0.94f, 0.27f, 0.27f, 1.f), "Gerçek MVP verisi yok.");
            }
        } else {
            ImGui::PushFont(font_title);
            ImGui::Text("%s", app::profile_label(st.profile));
            ImGui::PopFont();
            ImGui::TextWrapped("%s", provider->scope_note().c_str());
            ImGui::TextDisabled("%s", provider->data_note().c_str());

            struct ModeChip { const char* label; QueryMode mode; };
            const ModeChip chips[] = {{"Hızlı", QueryMode::Fast}, {"Az Akt.", QueryMode::FewestTransfers},
                                      {"Dengeli", QueryMode::Balanced}, {"Konfor", QueryMode::Comfort},
                                      {"Az Durak", QueryMode::FewestStops}};
            const float chip_w = (ImGui::GetContentRegionAvail().x - 4 * 4) / 5;
            for (int i = 0; i < 5; ++i) {
                const bool chip_active = st.mode == chips[i].mode;
                if (chip_active) {
                    ImGui::PushStyleColor(ImGuiCol_Button, ImVec4(0.961f, 0.620f, 0.043f, 1.f));
                    ImGui::PushStyleColor(ImGuiCol_Text, ImVec4(0.07f, 0.09f, 0.11f, 1.f));
                }
                if (ImGui::Button(chips[i].label, ImVec2(chip_w, 28))) {
                    st.mode = chips[i].mode;
                    if (st.mode == QueryMode::Balanced) {
                        st.alpha = net.config.balanced.time; st.beta = net.config.balanced.transfer;
                        st.gamma = net.config.balanced.congestion;
                    }
                    if (st.mode == QueryMode::Comfort) {
                        st.alpha = net.config.comfort.time; st.beta = net.config.comfort.transfer;
                        st.gamma = net.config.comfort.congestion;
                    }
                    if (st.has_result) recompute(false);
                }
                if (chip_active) ImGui::PopStyleColor(2);
                if (i < 4) ImGui::SameLine(0, 4);
            }
            ImGui::Spacing();

            bool wchanged = false;
            if (ImGui::CollapsingHeader("Gelişmiş ayarlar")) {
                ImGui::TextDisabled("Süre ağırlığı: %.1f", st.alpha);
                ImGui::SetNextItemWidth(-1); wchanged |= ImGui::SliderFloat("##alpha", &st.alpha, 0.f, 3.f, "%.1f");
                ImGui::TextDisabled("Aktarma cezası (dk): %.0f", st.beta);
                ImGui::SetNextItemWidth(-1); wchanged |= ImGui::SliderFloat("##beta", &st.beta, 0.f, 30.f, "%.0f");
                ImGui::TextDisabled("Yoğunluk ağırlığı: %.0f", st.gamma);
                ImGui::SetNextItemWidth(-1); wchanged |= ImGui::SliderFloat("##gamma", &st.gamma, 0.f, 30.f, "%.0f");
                if (wchanged && st.has_result) { st.mode = QueryMode::Balanced; recompute(false); }
            }
            if (ImGui::Checkbox("Seferli mod (beklemeler dahil)", &st.timed)) st.mark_stale();
            ImGui::Spacing();

            ImGui::PushStyleColor(ImGuiCol_Button, ImVec4(0.961f, 0.620f, 0.043f, 1.f));
            ImGui::PushStyleColor(ImGuiCol_Text, ImVec4(0.07f, 0.09f, 0.11f, 1.f));
            ImGui::PushStyleColor(ImGuiCol_ButtonHovered, ImVec4(1.f, 0.72f, 0.15f, 1.f));
            if (ImGui::Button("Rota Bul", ImVec2(-1, 40))) recompute(true);
            ImGui::PopStyleColor(3);
            if (!st.can_compute()) ImGui::TextDisabled("%s", st.compute_blocker().c_str());
        }

        // Alternatif sekmeleri (iki profil için ortak model).
        if (st.has_result && st.routes.size() > 1) {
            ImGui::Spacing();
            for (std::size_t i = 0; i < st.routes.size(); ++i) {
                char lbl[32]; std::snprintf(lbl, sizeof(lbl), "Rota %d", (int)i + 1);
                const bool active = (int)i == st.selected_route;
                if (active) ImGui::PushStyleColor(ImGuiCol_Button, ImVec4(0.13f, 0.17f, 0.22f, 1.f));
                if (ImGui::Button(lbl)) select_route((int)i);
                if (active) ImGui::PopStyleColor();
                if (i + 1 < st.routes.size()) ImGui::SameLine();
            }
        }

        // Arama önerileri: panelin akışını bozmadan en son çizilen alt pencereler.
        auto draw_popup = [&](SearchField& f, bool is_origin) {
            if (!f.open) return;
            if (ImGui::IsMouseClicked(ImGuiMouseButton_Left)) {
                const ImVec2 mp = ImGui::GetMousePos();
                auto inside = [](ImVec2 p, ImVec2 mn, ImVec2 mx) {
                    return p.x >= mn.x && p.x <= mx.x && p.y >= mn.y && p.y <= mx.y;
                };
                if (!inside(mp, f.popup_min, f.popup_max) && !inside(mp, f.input_min, f.input_max))
                    f.open = false;
            }
            if (!f.open) return;
            const float row_h = suggestion_row_height();
            const float rows = f.hits.empty() ? 1.f : std::min(10.f, (float)f.hits.size());
            const float w = std::min(f.input_max.x + 34.f, (float)win_w - 12.f) - f.input_min.x;
            const float h = rows * (row_h + 2.f) + 16.f;
            const ImVec2 saved_cursor = ImGui::GetCursorScreenPos();
            ImGui::SetCursorScreenPos(ImVec2(f.input_min.x, f.input_max.y + 3));
            ImGui::PushStyleVar(ImGuiStyleVar_ChildRounding, 6.f);
            ImGui::PushStyleVar(ImGuiStyleVar_ChildBorderSize, 1.f);
            ImGui::PushStyleVar(ImGuiStyleVar_WindowPadding, ImVec2(6, 6));
            ImGui::PushStyleVar(ImGuiStyleVar_ItemSpacing, ImVec2(8, 0));
            ImGui::PushStyleColor(ImGuiCol_ChildBg, ImVec4(0.098f, 0.129f, 0.169f, 1.f));
            ImGui::PushStyleColor(ImGuiCol_Border, ImVec4(0.961f, 0.620f, 0.043f, 0.55f));
            ImGui::BeginChild(is_origin ? "##sug_from" : "##sug_to", ImVec2(w, h), true,
                              ImGuiWindowFlags_NoScrollbar | ImGuiWindowFlags_NoScrollWithMouse);
            if (f.hits.empty()) {
                ImGui::TextDisabled("Bu aramayla eşleşen yer bulunamadı");
            } else {
                for (std::size_t i = 0; i < f.hits.size(); ++i) {
                    const app::SearchHit& hit = f.hits[i];
                    const app::PlaceInfo p = provider->place(hit.place);
                    const bool sel = (int)i == f.highlight;
                    ImGui::PushID((int)i);
                    const ImVec2 p0 = ImGui::GetCursorScreenPos();
                    const float row_w = ImGui::GetContentRegionAvail().x;
                    if (ImGui::Selectable("##row", sel, 0, ImVec2(row_w, row_h)))
                        pick(f, hit.place, is_origin);
                    if (ImGui::IsItemHovered()) f.highlight = (int)i;
                    ImDrawList* dl = ImGui::GetWindowDrawList();
                    std::string right = p.district;
                    const std::string lines = place_lines(p);
                    if (!right.empty() && !lines.empty()) right += " · ";
                    right += lines;
                    if (hit.kind == MatchKind::Fuzzy) right += "  ~";
                    const float pad = 6.f;
                    const float right_w = ImGui::CalcTextSize(right.c_str()).x;
                    const float max_name_w = std::max(40.f, row_w - right_w - pad * 3);
                    std::string nm = p.name;
                    if (ImGui::CalcTextSize(nm.c_str()).x > max_name_w) {
                        while (!nm.empty() && ImGui::CalcTextSize((nm + "…").c_str()).x > max_name_w) {
                            std::size_t start = nm.size() - 1;
                            while (start > 0 && (static_cast<unsigned char>(nm[start]) & 0xC0) == 0x80) --start;
                            nm.erase(start);
                        }
                        nm += "…";
                    }
                    const float ty = p0.y + (row_h - ImGui::GetTextLineHeight()) * 0.5f;
                    const ImU32 c_name = sel ? IM_COL32(24, 28, 34, 255) : IM_COL32(232, 238, 245, 255);
                    const ImU32 c_side = sel ? IM_COL32(64, 70, 78, 255) : IM_COL32(150, 162, 176, 255);
                    ImFont* fnt = ImGui::GetFont();
                    const float fsz = ImGui::GetFontSize();
                    dl->AddText(fnt, fsz, ImVec2(p0.x + pad, ty), c_name, nm.c_str());
                    dl->AddText(fnt, fsz, ImVec2(p0.x + row_w - right_w - pad, ty), c_side, right.c_str());
                    ImGui::PopID();
                }
            }
            f.popup_min = ImGui::GetWindowPos();
            const ImVec2 sz = ImGui::GetWindowSize();
            f.popup_max = ImVec2(f.popup_min.x + sz.x, f.popup_min.y + sz.y);
            ImGui::EndChild();
            ImGui::PopStyleColor(2);
            ImGui::PopStyleVar(4);
            ImGui::SetCursorScreenPos(saved_cursor);
        };
        draw_popup(from_field, true);
        draw_popup(to_field, false);
        ImGui::End();

        // ---- Şematik durak kartı (yalnız demo) ----
        if (st.profile == app::Profile::Demo && umap.has_card()) {
            const StopCard& card = schematic_map.card();
            const float map_r = (float)win_w - kPanelW;
            ImVec2 pos(card.pos.x + 14, card.pos.y + 14);
            pos.x = std::min(pos.x, map_r - 300.f);
            pos.x = std::max(pos.x, 8.f);
            pos.y = std::min(pos.y, map_height - 150.f);
            pos.y = std::max(pos.y, 8.f);
            ImGui::SetNextWindowPos(pos, ImGuiCond_Always);
            ImGui::Begin("##stopcard", nullptr, ImGuiWindowFlags_NoTitleBar | ImGuiWindowFlags_NoResize |
                         ImGuiWindowFlags_NoMove | ImGuiWindowFlags_NoSavedSettings |
                         ImGuiWindowFlags_NoFocusOnAppearing | ImGuiWindowFlags_NoNavFocus |
                         ImGuiWindowFlags_AlwaysAutoResize);
            if (ImGui::IsKeyPressed(ImGuiKey_Escape)) schematic_map.close_card();
            if (!card.candidates.empty()) {
                ImGui::TextDisabled("Yakın duraklar — birini seçin:");
                int picked = -1;
                for (int s : card.candidates) {
                    char lbl[256];
                    std::snprintf(lbl, sizeof(lbl), "%s  ·  %s", net.stops[s].name.c_str(),
                                  net.stops[s].district.c_str());
                    if (ImGui::Selectable(lbl)) picked = s;
                }
                if (picked >= 0) schematic_map.pick_card_candidate(picked);
                if (ImGui::SmallButton("Kapat")) schematic_map.close_card();
            } else if (card.stop >= 0) {
                const Stop& s = net.stops[card.stop];
                ImGui::PushFont(font_title);
                ImGui::Text("%s", s.name.c_str());
                ImGui::PopFont();
                std::string lines;
                for (int li : net.stop_lines[card.stop]) {
                    if (!lines.empty()) lines += ", ";
                    lines += net.lines[li].id;
                }
                ImGui::TextDisabled("%s · %s", s.district.c_str(), lines.c_str());
                if (ImGui::Button("Başlangıç yap")) {
                    st.select_origin(card.stop, s.name);
                    std::snprintf(from_field.buf, sizeof(from_field.buf), "%s", s.name.c_str());
                    schematic_map.close_card();
                }
                ImGui::SameLine();
                if (ImGui::Button("Varış yap")) {
                    st.select_dest(card.stop, s.name);
                    std::snprintf(to_field.buf, sizeof(to_field.buf), "%s", s.name.c_str());
                    schematic_map.close_card();
                }
                ImGui::SameLine();
                if (ImGui::SmallButton("✕")) schematic_map.close_card();
            }
            ImGui::End();
        }

        // ---- OSM istasyon seçim kartı (gerçek profil) ----
        if (st.profile == app::Profile::Real && st.pending_place >= 0 &&
            st.pending_place < provider->place_count()) {
            const app::PlaceInfo p = provider->place(st.pending_place);
            ImGui::SetNextWindowPos(ImVec2(12, 190), ImGuiCond_Always);
            ImGui::SetNextWindowBgAlpha(0.97f);
            ImGui::Begin("##osmcard", nullptr, ImGuiWindowFlags_NoTitleBar | ImGuiWindowFlags_NoResize |
                         ImGuiWindowFlags_NoMove | ImGuiWindowFlags_NoSavedSettings |
                         ImGuiWindowFlags_NoFocusOnAppearing | ImGuiWindowFlags_AlwaysAutoResize);
            ImGui::PushFont(font_title);
            ImGui::Text("%s", p.name.c_str());
            ImGui::PopFont();
            ImGui::TextDisabled("%s · %s", p.district.c_str(), place_lines(p).c_str());
            if (ImGui::Button("Başlangıç yap")) {
                st.select_origin(st.pending_place, p.name);
                std::snprintf(from_field.buf, sizeof(from_field.buf), "%s", p.name.c_str());
            }
            ImGui::SameLine();
            if (ImGui::Button("Varış yap")) {
                st.select_dest(st.pending_place, p.name);
                std::snprintf(to_field.buf, sizeof(to_field.buf), "%s", p.name.c_str());
            }
            ImGui::SameLine();
            if (ImGui::SmallButton("✕")) st.pending_place = -1;
            ImGui::End();
        }

        // ---- Tam genişlikli, yeniden boyutlandırılabilir güzergâh paneli ----
        ImGui::SetNextWindowPos(ImVec2(0, map_height), ImGuiCond_Always);
        ImGui::SetNextWindowSize(ImVec2((float)win_w, panel_height), ImGuiCond_Always);
        ImGui::Begin("##route_panel", nullptr, ImGuiWindowFlags_NoDecoration | ImGuiWindowFlags_NoMove |
                     ImGuiWindowFlags_NoSavedSettings | ImGuiWindowFlags_NoBringToFrontOnFocus);
        ImGui::InvisibleButton("##resize_route", ImVec2(std::max(1.f, (float)win_w - 32.f), 6.f));
        if (itinerary_expanded && ImGui::IsItemActive()) {
            itinerary_height = std::max(80.f, std::min((float)win_h - kBottomH - 180.f,
                                                       itinerary_height - ImGui::GetIO().MouseDelta.y));
        }
        if (ImGui::IsItemHovered()) ImGui::SetMouseCursor(ImGuiMouseCursor_ResizeNS);
        if (ImGui::SmallButton(itinerary_expanded ? "Güzergâhı daralt" : "Güzergâhı aç"))
            itinerary_expanded = !itinerary_expanded;
        ImGui::SameLine();
        ImGui::TextDisabled("GÜZERGÂH · yükseklik için üst çizgiyi sürükleyin");
        if (itinerary_expanded) {
            ImGui::BeginChild("##route_steps", ImVec2(0, 0), false, ImGuiWindowFlags_HorizontalScrollbar);
            if (const app::RouteResult* r = st.current()) {
                if (r->found) {
                    ImGui::TextWrapped("%s", app::route_count_summary(*r).c_str());
                    if (r->time_known) {
                        ImGui::PushFont(font_big);
                        ImGui::TextColored(ImVec4(0.961f, 0.620f, 0.043f, 1.f), "%s dk",
                                           fmt1(known_total_time(*r)).c_str());
                        ImGui::PopFont();
                        ImGui::TextWrapped("%s", r->time_note.c_str());
                    } else {
                        ImGui::TextWrapped("%s", r->time_note.c_str());
                    }
                    if (st.result_stale)
                        ImGui::TextColored(ImVec4(0.961f, 0.620f, 0.043f, 1.f),
                                           "Seçim değişti — sonuç güncel değil.");
                    ImGui::Separator();
                    for (std::size_t i = 0; i < r->legs.size(); ++i) {
                        const app::RouteLeg& leg = r->legs[i];
                        ImGui::PushID((int)i);
                        std::string label;
                        if (leg.transfer) {
                            label = "⇄ Aktarma · " + leg.from_name + " → " + leg.to_name;
                            if (leg.time_known) label += " · " + fmt1(leg.time_min) + " dk";
                            else label += " · süre/geometri bilinmiyor";
                        } else {
                            label = leg.line + " · " + leg.from_name + " → " + leg.to_name;
                            label += " · " + std::to_string(leg.ride_segments) + " sürüş segmenti";
                            if (leg.time_known) label += " · " + fmt1(leg.time_min) + " dk";
                            else label += " · süre bilinmiyor";
                        }
                        const bool selected = (int)i == st.selected_leg;
                        if (leg.transfer) {
                            ImGui::PushStyleColor(ImGuiCol_Text, ImVec4(1.f, 0.70f, 0.25f, 1.f));
                        } else {
                            ImGui::PushStyleColor(ImGuiCol_Text, line_color_im(net, leg.line));
                        }
                        if (ImGui::Selectable(label.c_str(), selected)) {
                            st.selected_leg = (int)i;
                            umap.set_current(r);
                            umap.set_selected_leg((int)i);
                            umap.focus_leg((int)i);
                        }
                        ImGui::PopStyleColor();
                        if (!leg.transfer && !leg.stops.empty()) {
                            ImGui::PushStyleColor(ImGuiCol_Text, ImVec4(0.65f, 0.70f, 0.75f, 1.f));
                            ImGui::TextWrapped("%s", join(leg.stops, " → ").c_str());
                            ImGui::PopStyleColor();
                        } else if (leg.transfer) {
                            ImGui::TextDisabled("%s", leg.note.c_str());
                        }
                        ImGui::PopID();
                    }
                } else {
                    ImGui::TextColored(ImVec4(0.94f, 0.27f, 0.27f, 1.f), "%s", r->error.c_str());
                }
            } else {
                ImGui::TextDisabled("Rota hesaplandığında adımlar burada gösterilir.");
            }
            ImGui::EndChild();
        }
        ImGui::End();

        // ---- Alt bar ----
        ImGui::SetNextWindowPos(ImVec2(0, win_h - kBottomH), ImGuiCond_Always);
        ImGui::SetNextWindowSize(ImVec2((float)win_w, kBottomH), ImGuiCond_Always);
        ImGui::Begin("##bottom", nullptr, ImGuiWindowFlags_NoTitleBar | ImGuiWindowFlags_NoCollapse |
                     ImGuiWindowFlags_HorizontalScrollbar | ImGuiWindowFlags_NoResize |
                     ImGuiWindowFlags_NoMove | ImGuiWindowFlags_NoSavedSettings |
                     ImGuiWindowFlags_NoBringToFrontOnFocus);
        if (st.profile == app::Profile::Demo) {
            ImGui::TextDisabled("Saat");
            ImGui::SameLine();
            int hour_val = st.hour >= 0 ? st.hour : 480;
            ImGui::SetNextItemWidth(160);
            if (ImGui::SliderInt("##hour", &hour_val, 360, 1439, " ")) {
                st.hour = hour_val;
                if (st.has_result) recompute(false);
            }
            ImGui::SameLine();
            ImGui::TextColored(ImVec4(0.961f, 0.620f, 0.043f, 1.f), "%s",
                               fmt_hhmm(st.hour >= 0 ? st.hour : hour_val).c_str());
            ImGui::SameLine();
            bool profile_on = st.hour >= 0;
            if (ImGui::Checkbox("Profil", &profile_on)) {
                st.hour = profile_on ? hour_val : -1;
                if (st.has_result) recompute(false);
            }
            ImGui::SameLine(); ImGui::TextDisabled("|"); ImGui::SameLine();
            if (ImGui::Button(st.edit_mode ? "Düzenleme: AÇIK" : "Düzenleme: kapalı")) {
                st.edit_mode = !st.edit_mode;
                st.toast(st.edit_mode ? "Düzenleme: segmente tıkla=kapat/aç, sağ tık=yoğunluk"
                                      : "Düzenleme modu kapandı");
            }
            ImGui::SameLine();
            ImGui::BeginDisabled(!ed.can_undo());
            if (ImGui::Button("↶ Geri Al")) { ed.undo(); st.toast("Geri alındı."); if (st.has_result) recompute(false); }
            ImGui::EndDisabled();
            ImGui::SameLine();
            ImGui::BeginDisabled(!ed.can_redo());
            if (ImGui::Button("İleri Al ↷")) { ed.redo(); st.toast("İleri alındı."); if (st.has_result) recompute(false); }
            ImGui::EndDisabled();
            ImGui::SameLine();
            auto closed = ed.closed_segments();
            if (!closed.empty())
                ImGui::TextColored(ImVec4(0.94f, 0.27f, 0.27f, 1.f), "✕ %zu kapalı", closed.size());
            else
                ImGui::TextDisabled("kapalı yok");
            ImGui::SameLine();
            if (ImGui::Button("Toplu Sorgu")) {
                try {
                    auto reqs = io::load_requests(data + "/requests.json");
                    BatchProcessor bp(net);
                    auto results = bp.run(reqs);
                    st.batch_total = (int)results.size(); st.batch_done = st.batch_total;
                    ds::DynamicArray<RouteRequest> rs; ds::DynamicArray<Route> rr;
                    for (auto& res : results) { rs.push_back(res.req); rr.push_back(res.route); }
                    io::write_routes_json("results.json", net, rs, rr);
                    st.toast("Toplu sorgu: " + std::to_string(results.size()) + " sonuç → results.json");
                } catch (const std::exception& ex) { st.toast(ex.what(), true); }
            }
            if (st.batch_total > 0) { ImGui::SameLine(); ImGui::TextDisabled("%d/%d", st.batch_done, st.batch_total); }
            ImGui::SameLine();
            ImGui::Checkbox("Etiketler", &st.show_labels);
            ImGui::SameLine();
            ImGui::Checkbox("Yoğunluk", &st.show_congestion);
        } else {
            ImGui::TextDisabled("Gerçek MVP · süre, ücret, canlı sefer ve aktarma geometrisi yok");
            ImGui::SameLine(); ImGui::TextDisabled("|"); ImGui::SameLine();
            ImGui::Checkbox("İstasyonlar", &osm.markers);
            ImGui::SameLine();
            ImGui::Checkbox("Ağ çizgileri", &osm.show_network);
            ImGui::SameLine();
            if (ImGui::Button("Rotaya sığdır")) {
                const app::RouteResult* r = st.current();
                if (r && r->found) umap.focus_route(r->overlay);
                else umap.fit();
            }
        }
        ImGui::End();

        // ---- Hover ipucu ----
        if (!ImGui::GetIO().WantCaptureMouse) {
            const int h = umap.hover_stop();
            if (h >= 0 && h < provider->place_count()) {
                const app::PlaceInfo p = provider->place(h);
                ImGui::SetTooltip("%s\n%s · %s", p.name.c_str(), p.district.c_str(), place_lines(p).c_str());
            }
        }

        // ---- Bildirimler ----
        float ty = win_h - kBottomH - 40;
        for (std::size_t i = st.toasts.size(); i-- > 0;) {
            const Toast& t = st.toasts[i];
            ImGui::SetNextWindowPos(ImVec2(12, ty), ImGuiCond_Always);
            ImGui::SetNextWindowBgAlpha(std::min(0.92f, t.ttl));
            ImGui::Begin(("##toast" + std::to_string(i)).c_str(), nullptr,
                         ImGuiWindowFlags_NoDecoration | ImGuiWindowFlags_AlwaysAutoResize |
                         ImGuiWindowFlags_NoSavedSettings | ImGuiWindowFlags_NoFocusOnAppearing |
                         ImGuiWindowFlags_NoNav);
            if (t.warn) ImGui::TextColored(ImVec4(0.94f, 0.27f, 0.27f, 1.f), "%s", t.text.c_str());
            else ImGui::Text("%s", t.text.c_str());
            ImGui::End();
            ty -= 36;
        }

        ImGui::SFML::Render(window);
        window.display();
        ++frame;

        if (!screenshot.empty() && frame >= (frames > 0 ? frames : 30)) {
            sf::Texture tex;
            tex.create(window.getSize().x, window.getSize().y);
            tex.update(window);
            if (tex.copyToImage().saveToFile(screenshot))
                std::cout << "Ekran görüntüsü: " << screenshot << "\n";
            running = false;
        }
    }
    ImGui::SFML::Shutdown();
    return 0;
}
