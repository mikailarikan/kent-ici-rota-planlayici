// ============================================================================
// RotaİST — gui/main_gui.cpp
// SFML + Dear ImGui arayüzü. Tek çekirdek (Network/Planner/Editor) üzerine
// ince bir sunum katmanı: harita + sağ panel + alt bar + bildirimler.
//
// ARAMA ALANLARI: her alan bağımsız bir autocomplete durumuna sahiptir
// (SearchField). Öneri penceresi input'un altında, kalıcı bir child window'dur:
//  * fareyle seçim (tıklama listeyi kapatmaz, seçim yapar),
//  * ↑/↓ gezinme, Enter onay, Esc önce listeyi kapatır,
//  * dışarı tıklama kapatır; iki alanın durumu birbirinden bağımsızdır.
// Seçim kanonik indeksle (GuiState::origin/dest) tutulur; metin değişince
// seçim geçersiz olur (bkz. state.hpp).
//
// Çalıştırma: rotaist-gui [--data DIR] [--demo] [--screenshot out.png --frames N]
// --demo: Levent→Kadıköy 08:00 rotasını yüklü açar (sunum/ekran görüntüsü).
// --demo-card: Kadıköy için durak seçim kartını açık açar (doğrulama).
// ============================================================================
#include "map_view.hpp"
#include "real_gui.hpp"
#include "map/osm_map.hpp"
#include "nlohmann/json.hpp"
#include "../io/loader.hpp"
#include "../service/planner.hpp"
#include "../service/editor.hpp"
#include "../service/batch.hpp"
#include "../service/search.hpp"
#include "../core/types.hpp"
#include "imgui.h"
#include "imgui_internal.h"
#include "imgui-SFML.h"
#include <SFML/Graphics.hpp>
#include <iostream>
#include <cstring>
#include <cmath>
#include <algorithm>
#include <fstream>

using namespace rotaist;
using namespace rotaist::gui;

namespace {

const float kPanelW = 400.f;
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
    // Öneri listesi: seçili satır tam opak (tema Header rengi saydam kalıyordu).
    c[ImGuiCol_Header]          = ImVec4(0.961f, 0.620f, 0.043f, 1.f);
    c[ImGuiCol_HeaderHovered]   = ImVec4(0.180f, 0.230f, 0.300f, 1.f);
    c[ImGuiCol_HeaderActive]    = ImVec4(0.961f, 0.620f, 0.043f, 1.f);
}

ImVec4 line_color(const Line& ln) {
    auto h2 = [](char c) { return c <= '9' ? c - '0' : (c | 32) - 'a' + 10; };
    if (ln.color.size() == 7)
        return ImVec4((h2(ln.color[1]) * 16 + h2(ln.color[2])) / 255.f,
                      (h2(ln.color[3]) * 16 + h2(ln.color[4])) / 255.f,
                      (h2(ln.color[5]) * 16 + h2(ln.color[6])) / 255.f, 1.f);
    return ImVec4(0.6f, 0.6f, 0.6f, 1.f);
}

std::string fmt1(double v) {
    char buf[32];
    if (std::abs(v - std::lround(v)) < 0.05) std::snprintf(buf, sizeof(buf), "%ld", std::lround(v));
    else std::snprintf(buf, sizeof(buf), "%.1f", v);
    return buf;
}

// Bir arama alanının bağımsız autocomplete durumu.
struct SearchField {
    char buf[256] = "";
    bool open = false;                          // öneri penceresi açık mı?
    int highlight = 0;                          // klavye/fare ile işaretli öneri
    ds::DynamicArray<SearchHit> hits;           // sıralı öneriler
    ImVec2 input_min{0, 0}, input_max{0, 0};    // input dikdörtgeni (popup konum)
    ImVec2 popup_min{0, 0}, popup_max{0, 0};    // popup dikdörtgeni (dışarı tıklama)
};

// Öneri satırı: ad (kalın) + ilçe · hat rozetleri tek satırda, taşmadan kırpılır.
static float suggestion_row_height() { return ImGui::GetTextLineHeightWithSpacing() + 8.f; }

} // namespace

int main(int argc, char** argv) {
    std::string data = "data", screenshot;
    int frames = 0, win_w = 1280, win_h = 800;
    bool demo = false, headless = false, demo_card = false;
    bool schematic = false;
    bool real_mode = false;
    TileConfig tile_config;
    try { std::ifstream f("data/map_config.json"); if(f){nlohmann::json j;f>>j;tile_config.url=j.value("tile_url",tile_config.url);tile_config.user_agent=j.value("user_agent",tile_config.user_agent);tile_config.cache_dir=j.value("cache_dir",tile_config.cache_dir);} } catch(const std::exception& e){std::cerr << "Harita yapılandırması: " << e.what() << "\n";return 1;}
    std::string demo_typing;   // --demo-typing <metin>: autocomplete popup'ı açık başlat
    for (int i = 1; i < argc; ++i) {
        std::string a = argv[i];
        auto next = [&]() -> std::string { return i + 1 < argc ? argv[++i] : ""; };
        if (a == "--data") data = next();
        else if (a == "--screenshot") { screenshot = next(); headless = true; }
        else if (a == "--frames") frames = std::stoi(next());
        else if (a == "--width") win_w = std::stoi(next());
        else if (a == "--height") win_h = std::stoi(next());
        else if (a == "--demo") demo = true;
        else if (a == "--demo-card") demo_card = true;
        else if (a == "--demo-typing" && i + 1 < argc) demo_typing = std::string(argv[++i]);
        else if (a == "--headless") headless = true;
        else if (a == "--schematic") schematic = true;
        else if (a == "--real") real_mode = true;
        else if (a == "--offline") tile_config.offline = true;
        else if (a == "--tile-url") tile_config.url = next();
        else if (a == "--tile-cache") tile_config.cache_dir = next();
        else if (a == "--allow-local-http") tile_config.allow_insecure_localhost = true;
    }

    if(real_mode) return run_real_gui(win_w,win_h,data,tile_config,demo,screenshot,frames);

    Network net;
    try { net = io::load_network(data); }
    catch (const std::exception& e) { std::cerr << "Yükleme hatası: " << e.what() << "\n"; return 1; }
    StopSearchService search(net);   // GUI + CLI ortak arama servisi

    sf::RenderWindow window(sf::VideoMode(win_w, win_h), "RotaİST — Kent İçi Rota ve Hat Planlayıcı",
                            sf::Style::Titlebar | sf::Style::Close | sf::Style::Resize);
    window.setFramerateLimit(60);
    if (!ImGui::SFML::Init(window)) { std::cerr << "ImGui başlatılamadı\n"; return 1; }
    if (headless) ImGui::GetIO().ConfigFlags |= ImGuiConfigFlags_NoMouseCursorChange;

    // Türkçe + semboller için glif aralıkları
    static const ImWchar ranges[] = {
        0x0020, 0x00FF, 0x0100, 0x017F, 0x2000, 0x206F,
        0x2190, 0x21FF, 0x25A0, 0x25FF, 0x2700, 0x27BF, 0
    };
    ImGuiIO& imgui_io = ImGui::GetIO();
    // Klavye gezinmesi (ok/Tab) autocomplete tarafından elle yönetilir;
    // ImGui'nin nav sistemi kapatılır ki ok tuşları önerilerde çalışsın.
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
    MapView map(net, sf_font);
    OsmMap osm(tile_config, sf_font, data);
    NetworkEditor ed(net);
    RoutePlanner pl(net);
    map.set_rect(0, 0, win_w - kPanelW, std::max(1.f, win_h - kBottomH - 220.f));
    map.fit();

    SearchField from_field, to_field;
    int focus_request = 0;   // Tab ile alanlar arası odak (1 = NEREDEN, 2 = NEREYE)

    auto line_ids_of = [&](int stop) {
        std::string out;
        if (stop >= 0 && stop < (int)net.stop_lines.size())
            for (int li : net.stop_lines[stop]) { if (!out.empty()) out += ", "; out += net.lines[li].id; }
        return out;
    };
    auto modes_of = [&](int stop) {
        std::string out;
        if (stop >= 0 && stop < (int)net.stop_lines.size())
            for (int li : net.stop_lines[stop]) {
                const std::string& m = net.lines[li].mode;
                if (out.find(m) == std::string::npos) { if (!out.empty()) out += ", "; out += m; }
            }
        return out;
    };

    // Öneriden seçim: metin + kanonik indeks atomik güncellenir.
    auto pick = [&](SearchField& f, int stop, bool is_origin) {
        const std::string& name = net.stops[stop].name;
        std::snprintf(f.buf, sizeof(f.buf), "%s", name.c_str());
        if (is_origin) st.select_origin(stop, name);
        else st.select_dest(stop, name);
        net.name_trie.record_usage(name);
        f.open = false;
        ImGui::ClearActiveID(); // prevent InputText's edit buffer overwriting the chosen name

    };

    auto recompute = [&](bool focus) {
        std::string blocker = st.compute_blocker();
        if (!blocker.empty()) { st.toast(blocker, true); return; }
        int f = st.origin, t = st.dest;   // doğrulanmış kanonik indeksler
        net.set_hour(st.hour);
        net.config.balanced = Weights{st.alpha, st.beta, st.gamma};
        int depart = st.timed ? (st.hour >= 0 ? st.hour : 480) : -1;
        st.routes = pl.with_alternatives(f, t, st.mode, depart, 3);
        st.has_result = true;
        st.result_stale = false;
        st.selected_route = 0;
        net.name_trie.record_usage(net.stops[f].name);
        net.name_trie.record_usage(net.stops[t].name);
        if (focus && !st.routes.empty()) map.focus_route(st.routes[0]);
    };

    if (demo) {
        int f = search.resolve_exact("Levent");
        int t = search.resolve_exact("Kadıköy");
        if (f >= 0 && t >= 0) {
            st.select_origin(f, net.stops[f].name);
            st.select_dest(t, net.stops[t].name);
            std::snprintf(from_field.buf, sizeof(from_field.buf), "%s", net.stops[f].name.c_str());
            std::snprintf(to_field.buf, sizeof(to_field.buf), "%s", net.stops[t].name.c_str());
            st.hour = 8 * 60;
            recompute(true);
            st.toast("Demo: Levent → Kadıköy, 08:00 yoğunluk profili");
        }
    }
    if (!demo_typing.empty()) {
        // Doğrulama: NEREDEN alanına metin yazılmış ve öneri listesi açık.
        std::snprintf(from_field.buf, sizeof(from_field.buf), "%s", demo_typing.c_str());
        st.edit_origin_text(from_field.buf);
        from_field.hits = search.search(from_field.buf, 10);
        from_field.highlight = 0;
        from_field.open = true;
        focus_request = 1;
        map.close_card();
    }
    if (demo_card) {
        int s = search.resolve_exact("Kadıköy");
        if (s >= 0) map.open_card_for(s);
    }

    float itinerary_height = 220.f;
    bool itinerary_expanded = true;
    int selected_leg = -1;
    sf::Clock clock;
    int frame = 0;
    bool running = true;
    while (running && window.isOpen()) {
        sf::Time delta = clock.restart();
        sf::Event e;
        while (window.pollEvent(e)) {
            // Escape must not reach InputText while an autocomplete is open:
            // ImGui otherwise restores the text from when editing started.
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
                        pick(*f, f->hits[f->highlight].stop, f == &from_field);
                        continue;
                    }
                }
            }
            ImGui::SFML::ProcessEvent(window, e);
            if (e.type == sf::Event::Resized) {
                win_w = static_cast<int>(e.size.width);
                win_h = static_cast<int>(e.size.height);
                window.setView(sf::View(sf::FloatRect(0.f, 0.f, (float)win_w, (float)win_h)));
                map.set_rect(0, 0, std::max(1.f, win_w - kPanelW), std::max(1.f, win_h - kBottomH));
            }
            if (e.type == sf::Event::Closed) running = false;
            if (e.type == sf::Event::KeyPressed) {
                // Metin alanı odaktayken Ctrl+Z/Y metin düzenleyicininindir;
                // ağ editörünün undo/redo'su yalnız harita odağındayken çalışır.
                bool text_active = ImGui::GetIO().WantTextInput;
                bool popup_open = from_field.open || to_field.open || map.card().open;
                if (e.key.control && e.key.code == sf::Keyboard::Z) {
                    if (!text_active && ed.undo()) { st.toast("Geri alındı."); if (st.has_result) recompute(false); }
                } else if (e.key.control && e.key.code == sf::Keyboard::Y) {
                    if (!text_active && ed.redo()) { st.toast("İleri alındı."); if (st.has_result) recompute(false); }
                } else if (e.key.code == sf::Keyboard::Escape) {
                    // Esc önce autocomplete/kartı kapatır; düzenleme modu korunur.
                    if (!popup_open) st.edit_mode = false;
                }
            }
            if (!schematic && (e.type == sf::Event::MouseButtonReleased || e.type == sf::Event::LostFocus)) osm.handle_event(e);
            if (!ImGui::GetIO().WantCaptureMouse) {
                if (!schematic) osm.handle_event(e);
                MapAction act = schematic ? map.handle_event(e, st) : MapAction{};
                if (act.type == MapAction::SetOrigin) {
                    st.select_origin(act.stop, net.stops[act.stop].name);
                    std::snprintf(from_field.buf, sizeof(from_field.buf), "%s", st.from_text.c_str());
                } else if (act.type == MapAction::SetDest) {
                    st.select_dest(act.stop, net.stops[act.stop].name);
                    std::snprintf(to_field.buf, sizeof(to_field.buf), "%s", st.to_text.c_str());
                } else if (act.type == MapAction::ToggleSegment) {
                    const RideEdge& re = net.rides[act.ride];
                    std::string lid = net.lines[re.line].id;
                    std::string a = net.stops[re.from_stop].name, b = net.stops[re.to_stop].name;
                    try {
                        std::string w = re.closed ? ed.reopen_segment(lid, a, b) : ed.close_segment(lid, a, b);
                        st.toast(re.closed ? "Segment açıldı: " + lid + " " + a + "–" + b
                                           : "Segment kapatıldı: " + lid + " " + a + "–" + b + " (Ctrl+Z geri alır)");
                        if (!w.empty()) st.toast(w, true);
                        if (st.has_result) recompute(false);
                    } catch (const std::exception& ex) { st.toast(ex.what(), true); }
                } else if (act.type == MapAction::CycleCongestion) {
                    const RideEdge& re = net.rides[act.ride];
                    int cur = re.congestion_override;
                    int nxt = cur >= 3 ? -1 : cur + 1;
                    try {
                        ed.set_segment_congestion(net.lines[re.line].id, net.stops[re.from_stop].name,
                                                  net.stops[re.to_stop].name, nxt);
                        st.toast("Yoğunluk: " + net.lines[re.line].id + " segment → " + (nxt < 0 ? "otomatik" : std::to_string(nxt)));
                        if (st.has_result) recompute(false);
                    } catch (const std::exception& ex) { st.toast(ex.what(), true); }
                }
            }
        }

        ImGui::SFML::Update(window, delta);
        const float panel_height = itinerary_expanded ? std::min(itinerary_height, std::max(80.f, win_h - kBottomH - 180.f)) : 66.f;
        const float map_height = std::max(1.f, win_h - kBottomH - panel_height);
        map.set_rect(0, 0, std::max(1.f, win_w - kPanelW), map_height);
        osm.set_rect(0, 0, std::max(1.f, win_w - kPanelW), map_height);
        map.update(delta.asSeconds(), st);
        for (std::size_t i = 0; i < st.toasts.size();) {
            st.toasts[i].ttl -= delta.asSeconds();
            if (st.toasts[i].ttl <= 0) {
                for (std::size_t j = i + 1; j < st.toasts.size(); ++j) st.toasts[j - 1] = st.toasts[j];
                st.toasts.pop_back();
            } else ++i;
        }

        // ---- Harita ----
        window.clear(sf::Color(15, 20, 27));
        if (schematic) map.draw(window, st); else osm.draw(window);

        // ---- Harita üstü bilgi çipi + zoom kontrolleri ----
        ImGui::SetNextWindowPos(ImVec2(12, 12), ImGuiCond_Always);
        ImGui::SetNextWindowBgAlpha(0.95f);
        ImGui::SetNextWindowSizeConstraints(ImVec2(50, 0), ImVec2(std::max(50.f, win_w - kPanelW - 24.f), 160.f));
        ImGui::Begin("##mapinfo", nullptr, ImGuiWindowFlags_NoDecoration | ImGuiWindowFlags_AlwaysAutoResize | ImGuiWindowFlags_NoSavedSettings | ImGuiWindowFlags_NoFocusOnAppearing | ImGuiWindowFlags_NoNav);
        if (schematic) ImGui::Text("Şematik demo ağı · %zu durak · %zu hat", net.stops.size(), net.lines.size());
        else { ImGui::Text("%s · İstanbul", osm.is_osm() ? "OpenStreetMap" : "Özel karo sağlayıcısı");
            ImGui::PushTextWrapPos(std::max(30.f, win_w - kPanelW - 56.f));
            ImGui::TextDisabled("%s · z%.0f", osm.status().c_str(), osm.zoom());
            ImGui::PopTextWrapPos(); }
        ImGui::End();

        ImGui::SetNextWindowPos(ImVec2(12, 95), ImGuiCond_Always);
        ImGui::SetNextWindowBgAlpha(0.85f);
        ImGui::Begin("##zoom", nullptr, ImGuiWindowFlags_NoDecoration | ImGuiWindowFlags_AlwaysAutoResize | ImGuiWindowFlags_NoSavedSettings | ImGuiWindowFlags_NoFocusOnAppearing | ImGuiWindowFlags_NoNav);
        if (ImGui::Button("+")) { sf::Event ev{}; ev.type = sf::Event::MouseWheelScrolled; ev.mouseWheelScroll.delta = 2; ev.mouseWheelScroll.x = (win_w - kPanelW) / 2; ev.mouseWheelScroll.y = map_height / 2; if(schematic) map.handle_event(ev, st); else osm.handle_event(ev); }
        ImGui::SameLine();
        if (ImGui::Button("-")) { sf::Event ev{}; ev.type = sf::Event::MouseWheelScrolled; ev.mouseWheelScroll.delta = -2; ev.mouseWheelScroll.x = (win_w - kPanelW) / 2; ev.mouseWheelScroll.y = map_height / 2; if(schematic) map.handle_event(ev, st); else osm.handle_event(ev); }
        ImGui::SameLine();
        if (ImGui::Button("Sığdır")) { if(schematic) map.fit(); else osm.reset(); }
        ImGui::SameLine();
        if(ImGui::Button(schematic ? "OSM" : "Şematik")) { schematic=!schematic; map.close_card(); }
        if (!schematic) { ImGui::Checkbox("Metro kaynak noktaları (doğrulanmamış)", &osm.markers); }
        ImGui::End();

        // ---- Sağ panel ----
        ImGui::SetNextWindowPos(ImVec2(win_w - kPanelW, 0), ImGuiCond_Always);
        ImGui::SetNextWindowSize(ImVec2(kPanelW, map_height), ImGuiCond_Always);
        ImGui::Begin("Rota Planla", nullptr, ImGuiWindowFlags_NoTitleBar | ImGuiWindowFlags_NoCollapse | ImGuiWindowFlags_NoResize | ImGuiWindowFlags_NoMove | ImGuiWindowFlags_NoSavedSettings | ImGuiWindowFlags_NoBringToFrontOnFocus);
        ImGui::PushFont(font_title);
        ImGui::Text("Rota Planla");
        if(!schematic) ImGui::TextDisabled("Rotalar demo ağıdır; OSM ile ilişkili değil.");
        ImGui::PopFont();
        if (!schematic && ImGui::CollapsingHeader("Koordinata ortala")) {
            static double latitude=41.025, longitude=28.98;
            ImGui::SetNextItemWidth(-1); ImGui::InputDouble("##latitude", &latitude, 0.0, 0.0, "Enlem: %.6f");
            ImGui::SetNextItemWidth(-1); ImGui::InputDouble("##longitude", &longitude, 0.0, 0.0, "Boylam: %.6f");
            const bool valid=std::isfinite(latitude) && std::isfinite(longitude) && latitude>=-85.05112878 && latitude<=85.05112878 && longitude>=-180 && longitude<=180;
            ImGui::BeginDisabled(!valid);
            if(ImGui::Button("Koordinata git")) osm.center_on(latitude,longitude,osm.zoom());
            ImGui::EndDisabled();
            if(!valid) ImGui::TextWrapped("Geçersiz WGS84 / Web Mercator koordinatı.");
        }
        ImGui::Spacing();

        // Arama alanı: etiket + input + temizleme butonu + seçim rozeti.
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
            bool active = ImGui::IsItemActive();
            ImGui::SameLine();
            if (ImGui::SmallButton("✕")) { f.buf[0] = '\0'; changed = true; }
            if (changed) {
                // Yazarken eski seçim geçersiz olur; öneriler tazelenir.
                if (is_origin) st.edit_origin_text(f.buf); else st.edit_dest_text(f.buf);
                f.hits = search.search(f.buf, 10);
                f.highlight = 0;
                // Odaklıyken açık kalır; aksi halde dışarı tıklama popup'ı kapatır.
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
                        if (!f.hits.empty()) pick(f, f.hits[f.highlight].stop, is_origin);
                        else if (st.can_compute()) recompute(true);
                    } else if (ImGui::IsKeyPressed(ImGuiKey_Escape)) {
                        f.open = false;  // yalnız öneri listesi kapanır
                    }
                } else if (ImGui::IsKeyPressed(ImGuiKey_Enter) || ImGui::IsKeyPressed(ImGuiKey_KeypadEnter)) {
                    if (st.can_compute()) recompute(true);
                }
            }
            int sel = is_origin ? st.origin : st.dest;
            if (sel >= 0) {
                ImGui::TextColored(ImVec4(0.13f, 0.78f, 0.37f, 1.f), "✓ %s", net.stops[sel].name.c_str());
                ImGui::SameLine();
                ImGui::TextDisabled("· %s · %s", net.stops[sel].district.c_str(), line_ids_of(sel).c_str());
            } else if (f.buf[0] != '\0') {
                ImGui::TextDisabled("Seçim yok — listeden seçin (↑↓ + Enter)");
            }
            ImGui::PopID();
        };

        draw_field(from_field, "NEREDEN", true);
        // Yer değiştirme
        if (ImGui::Button("⇅ Başlangıç ⇄ Varış")) {
            st.swap_selection();
            std::snprintf(from_field.buf, sizeof(from_field.buf), "%s", st.from_text.c_str());
            std::snprintf(to_field.buf, sizeof(to_field.buf), "%s", st.to_text.c_str());
            from_field.open = to_field.open = false;
        }
        draw_field(to_field, "NEREYE", false);
        ImGui::Spacing();

        // Mod çipleri
        struct ModeChip { const char* label; QueryMode mode; };
        const ModeChip chips[] = {{"Hızlı", QueryMode::Fast}, {"Az Akt.", QueryMode::FewestTransfers},
                                  {"Dengeli", QueryMode::Balanced}, {"Konfor", QueryMode::Comfort},
                                  {"Az Durak", QueryMode::FewestStops}};
        float chip_w = (ImGui::GetContentRegionAvail().x - 4 * 4) / 5;
        for (int i = 0; i < 5; ++i) {
            bool active = st.mode == chips[i].mode;
            if (active) {
                ImGui::PushStyleColor(ImGuiCol_Button, ImVec4(0.961f, 0.620f, 0.043f, 1.f));
                ImGui::PushStyleColor(ImGuiCol_Text, ImVec4(0.07f, 0.09f, 0.11f, 1.f));
            }
            if (ImGui::Button(chips[i].label, ImVec2(chip_w, 28))) {
                st.mode = chips[i].mode;
                if (st.mode == QueryMode::Balanced) { st.alpha = net.config.balanced.time; st.beta = net.config.balanced.transfer; st.gamma = net.config.balanced.congestion; }
                if (st.mode == QueryMode::Comfort) { st.alpha = net.config.comfort.time; st.beta = net.config.comfort.transfer; st.gamma = net.config.comfort.congestion; }
                if (st.has_result) recompute(false);
            }
            if (active) ImGui::PopStyleColor(2);
            if (i < 4) ImGui::SameLine(0, 4);
        }
        ImGui::Spacing();

        // Ağırlık kaydırıcıları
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
        if (!st.can_compute())
            ImGui::TextDisabled("%s", st.compute_blocker().c_str());
        ImGui::Spacing();

        // Sonuç kartı
        ImGui::BeginChild("result", ImVec2(-1, 86), true);
        if (const Route* r = st.current()) {
            ImGui::PushFont(font_big);
            ImGui::TextColored(ImVec4(0.961f, 0.620f, 0.043f, 1.f), "%s dk", fmt1(r->total_min).c_str());
            ImGui::PopFont();
            ImGui::Text("%d aktarma · %d durak · yoğunluk %s · %s", r->transfers, r->stop_count,
                        fmt1(r->congestion_score).c_str(), r->timed ? "seferli" : "statik");
            if (st.result_stale)
                ImGui::TextColored(ImVec4(0.961f, 0.620f, 0.043f, 1.f), "Seçim değişti — sonuç güncel değil, 'Rota Bul'a basın.");
        } else {
            ImGui::TextDisabled("Henüz rota yok — durakları seçip 'Rota Bul'a basın.");
        }
        ImGui::EndChild();

        // Alternatif sekmeleri
        if (st.has_result && st.routes.size() > 1) {
            for (std::size_t i = 0; i < st.routes.size(); ++i) {
                char lbl[32]; std::snprintf(lbl, sizeof(lbl), "Rota %d", (int)i + 1);
                bool active = (int)i == st.selected_route;
                if (active) ImGui::PushStyleColor(ImGuiCol_Button, ImVec4(0.13f, 0.17f, 0.22f, 1.f));
                if (ImGui::Button(lbl)) { st.selected_route = (int)i; selected_leg = -1; }
                if (active) ImGui::PopStyleColor();
                if (i + 1 < st.routes.size()) ImGui::SameLine();
            }
        }
        // Öneri pencereleri: panel içinde EN SON çizilen opak alt-pencereler.
        // Alttaki kartların üzerine biner; her alanın durumu bağımsızdır.
        auto draw_popup = [&](SearchField& f, bool is_origin) {
            if (!f.open) return;
            // Dışarı tıklama → kapat (input ve popup dikdörtgenleri dışında).
            if (ImGui::IsMouseClicked(ImGuiMouseButton_Left)) {
                ImVec2 mp = ImGui::GetMousePos();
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
            const float h = rows * (row_h + 2.f) + 16.f;   // satır aralığı payı + iç boşluk
            // Panelin akışını bozmamak için imleç konumu geri yüklenir.
            ImVec2 saved_cursor = ImGui::GetCursorScreenPos();
            ImGui::SetCursorScreenPos(ImVec2(f.input_min.x, f.input_max.y + 3));
            ImGui::PushStyleVar(ImGuiStyleVar_ChildRounding, 6.f);
            ImGui::PushStyleVar(ImGuiStyleVar_ChildBorderSize, 1.f);
            ImGui::PushStyleVar(ImGuiStyleVar_WindowPadding, ImVec2(6, 6));
            ImGui::PushStyleVar(ImGuiStyleVar_ItemSpacing, ImVec2(8, 0));   // satırlar tam sığsın
            ImGui::PushStyleColor(ImGuiCol_ChildBg, ImVec4(0.098f, 0.129f, 0.169f, 1.f));
            ImGui::PushStyleColor(ImGuiCol_Border, ImVec4(0.961f, 0.620f, 0.043f, 0.55f));
            ImGui::BeginChild(is_origin ? "##sug_from" : "##sug_to", ImVec2(w, h), true,
                              ImGuiWindowFlags_NoScrollbar | ImGuiWindowFlags_NoScrollWithMouse);
            if (f.hits.empty()) {
                ImGui::TextDisabled("Bu aramayla eşleşen durak bulunamadı");
            } else {
                for (std::size_t i = 0; i < f.hits.size(); ++i) {
                    const SearchHit& hit = f.hits[i];
                    const Stop& s = net.stops[hit.stop];
                    bool sel = (int)i == f.highlight;
                    ImGui::PushID((int)i);
                    ImVec2 p0 = ImGui::GetCursorScreenPos();
                    float row_w = ImGui::GetContentRegionAvail().x;
                    if (ImGui::Selectable("##row", sel, 0, ImVec2(row_w, row_h))) pick(f, hit.stop, is_origin);
                    if (ImGui::IsItemHovered()) f.highlight = (int)i;
                    // Satır: ad (sol) + ilçe · hatlar (sağ); taşan ad "…" ile kırpılır.
                    ImDrawList* dl = ImGui::GetWindowDrawList();
                    std::string right = s.district + " · " + line_ids_of(hit.stop);
                    if (hit.kind == MatchKind::Fuzzy) right += "  ~";
                    float pad = 6.f;
                    float right_w = ImGui::CalcTextSize(right.c_str()).x;
                    float max_name_w = std::max(40.f, row_w - right_w - pad * 3);
                    std::string nm = s.name;
                    if (ImGui::CalcTextSize(nm.c_str()).x > max_name_w) {
                        while (!nm.empty() && ImGui::CalcTextSize((nm + "…").c_str()).x > max_name_w) {
                            std::size_t start = nm.size() - 1;
                            while (start > 0 && (static_cast<unsigned char>(nm[start]) & 0xC0) == 0x80)
                                --start;
                            nm.erase(start);
                        }
                        nm += "…";
                    }
                    float ty = p0.y + (row_h - ImGui::GetTextLineHeight()) * 0.5f;
                    ImU32 c_name = sel ? IM_COL32(24, 28, 34, 255) : IM_COL32(232, 238, 245, 255);
                    ImU32 c_side = sel ? IM_COL32(64, 70, 78, 255) : IM_COL32(150, 162, 176, 255);
                    ImFont* fnt = ImGui::GetFont();
                    const float fsz = ImGui::GetFontSize();
                    dl->AddText(fnt, fsz, ImVec2(p0.x + pad, ty), c_name, nm.c_str());
                    dl->AddText(fnt, fsz, ImVec2(p0.x + row_w - right_w - pad, ty), c_side, right.c_str());
                    ImGui::PopID();
                }
            }
            f.popup_min = ImGui::GetWindowPos();
            ImVec2 sz = ImGui::GetWindowSize();
            f.popup_max = ImVec2(f.popup_min.x + sz.x, f.popup_min.y + sz.y);
            ImGui::EndChild();
            ImGui::PopStyleColor(2);
            ImGui::PopStyleVar(4);
            ImGui::SetCursorScreenPos(saved_cursor);
        };
        draw_popup(from_field, true);
        draw_popup(to_field, false);
        ImGui::End();

        // ---- Durak seçim kartı (harita üstü) ----
        if (schematic && map.card().open) {
            const StopCard& card = map.card();
            // Kart harita alanında kalmalı (sağ panele taşmaz).
            const float map_r = (float)win_w - kPanelW;
            ImVec2 pos(card.pos.x + 14, card.pos.y + 14);
            pos.x = std::min(pos.x, map_r - 300.f);
            pos.x = std::max(pos.x, 8.f);
            pos.y = std::min(pos.y, map_height - 150.f);
            pos.y = std::max(pos.y, 8.f);
            ImGui::SetNextWindowPos(pos, ImGuiCond_Always);
            ImGui::Begin("##stopcard", nullptr,
                         ImGuiWindowFlags_NoTitleBar | ImGuiWindowFlags_NoResize | ImGuiWindowFlags_NoMove |
                         ImGuiWindowFlags_NoSavedSettings | ImGuiWindowFlags_NoFocusOnAppearing |
                         ImGuiWindowFlags_NoNavFocus | ImGuiWindowFlags_AlwaysAutoResize);
            if (ImGui::IsKeyPressed(ImGuiKey_Escape)) map.close_card();
            if (!card.candidates.empty()) {
                ImGui::TextDisabled("Yakın duraklar — birini seçin:");
                int picked = -1;
                for (int s : card.candidates) {
                    char lbl[256];
                    std::snprintf(lbl, sizeof(lbl), "%s  ·  %s", net.stops[s].name.c_str(), net.stops[s].district.c_str());
                    if (ImGui::Selectable(lbl)) picked = s;
                }
                if (picked >= 0) map.pick_card_candidate(picked);
                if (ImGui::SmallButton("Kapat")) map.close_card();
            } else if (card.stop >= 0) {
                const Stop& s = net.stops[card.stop];
                ImGui::PushFont(font_title);
                ImGui::Text("%s", s.name.c_str());
                ImGui::PopFont();
                ImGui::TextDisabled("%s · %s", s.district.c_str(), modes_of(card.stop).c_str());
                for (int li : net.stop_lines[card.stop]) {
                    ImGui::PushStyleColor(ImGuiCol_Button, line_color(net.lines[li]));
                    ImGui::PushStyleColor(ImGuiCol_Text, ImVec4(1, 1, 1, 1));
                    ImGui::SmallButton(net.lines[li].id.c_str());
                    ImGui::PopStyleColor(2);
                    ImGui::SameLine();
                }
                ImGui::NewLine();
                if (!s.aliases.empty()) {
                    std::string al;
                    for (const std::string& a : s.aliases) { if (!al.empty()) al += ", "; al += a; }
                    ImGui::TextDisabled("Diğer adlar: %s", al.c_str());
                }
                if (ImGui::Button("Başlangıç yap")) {
                    st.select_origin(card.stop, s.name);
                    std::snprintf(from_field.buf, sizeof(from_field.buf), "%s", s.name.c_str());
                    map.close_card();
                }
                ImGui::SameLine();
                if (ImGui::Button("Varış yap")) {
                    st.select_dest(card.stop, s.name);
                    std::snprintf(to_field.buf, sizeof(to_field.buf), "%s", s.name.c_str());
                    map.close_card();
                }
                ImGui::SameLine();
                if (ImGui::SmallButton("Bilgi")) st.toast(describe_stop(net, card.stop));
                ImGui::SameLine();
                if (ImGui::SmallButton("✕")) map.close_card();
            }
            ImGui::End();
        }

        // Tam genişlikli güzergâh paneli. İçerik seçilen Route nesnesinden üretilir.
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
            if (const Route* r = st.current()) {
                ImGui::Text("%s dk · %d aktarma · %d durak · yürüyüş %s dk · bekleme %s dk%s",
                            fmt1(r->total_min).c_str(), r->transfers, r->stop_count,
                            fmt1(r->walk_min).c_str(), fmt1(r->wait_min).c_str(), st.result_stale ? " · GÜNCEL DEĞİL" : "");
                for (std::size_t i = 0; i < r->legs.size(); ++i) {
                    const Leg& leg = r->legs[i];
                    ImGui::PushID((int)i);
                    if (leg.is_transfer) {
                        ImGui::TextColored(ImVec4(1.f, 0.7f, 0.25f, 1.f), "⇄ Aktarma yürüyüşü: %s dk", fmt1(leg.walk_min).c_str());
                    } else if (leg.line >= 0 && leg.from_stop >= 0 && leg.to_stop >= 0) {
                        const Line& ln = net.lines[leg.line];
                        ImGui::PushStyleColor(ImGuiCol_Text, line_color(ln));
                        ImGui::Text("%s · %s", ln.id.c_str(), ln.mode.c_str());
                        ImGui::PopStyleColor();
                        ImGui::SameLine();
                        std::string label = net.stops[leg.from_stop].name + " → " + net.stops[leg.to_stop].name +
                                            " · " + fmt1(leg.ride_min) + " dk";
                        if (leg.wait_min > 0.01) label += " · bekleme " + fmt1(leg.wait_min) + " dk";
                        if (ImGui::Selectable(label.c_str(), selected_leg == (int)i)) {
                            selected_leg = (int)i;
                            if (schematic) map.focus_leg(leg);
                        }
                    }
                    ImGui::PopID();
                }
            } else ImGui::TextDisabled("Rota hesaplandığında adımlar burada gösterilir.");
            ImGui::EndChild();
        }
        ImGui::End();

        // ---- Alt bar ----
        ImGui::SetNextWindowPos(ImVec2(0, win_h - kBottomH), ImGuiCond_Always);
        ImGui::SetNextWindowSize(ImVec2(win_w, kBottomH), ImGuiCond_Always);
        ImGui::Begin("##bottom", nullptr, ImGuiWindowFlags_NoTitleBar | ImGuiWindowFlags_NoCollapse | ImGuiWindowFlags_HorizontalScrollbar | ImGuiWindowFlags_NoResize | ImGuiWindowFlags_NoMove | ImGuiWindowFlags_NoSavedSettings | ImGuiWindowFlags_NoBringToFrontOnFocus);
        ImGui::TextDisabled("Saat");
        ImGui::SameLine();
        int hour_val = st.hour >= 0 ? st.hour : 480;
        ImGui::SetNextItemWidth(160);
        if (ImGui::SliderInt("##hour", &hour_val, 360, 1439, " ")) {
            st.hour = hour_val;
            if (st.has_result) recompute(false);
        }
        ImGui::SameLine();
        ImGui::TextColored(ImVec4(0.961f, 0.620f, 0.043f, 1.f), "%s", fmt_hhmm(st.hour >= 0 ? st.hour : hour_val).c_str());
        ImGui::SameLine();
        bool profile_on = st.hour >= 0;
        if (ImGui::Checkbox("Profil", &profile_on)) {
            st.hour = profile_on ? hour_val : -1;
            if (st.has_result) recompute(false);
        }
        ImGui::SameLine(); ImGui::TextDisabled("|"); ImGui::SameLine();
        if (ImGui::Button(st.edit_mode ? "Düzenleme: AÇIK" : "Düzenleme: kapalı")) {
            st.edit_mode = !st.edit_mode;
            st.toast(st.edit_mode ? "Düzenleme modu: segmente tıkla=kapat/aç, sağ tık=yoğunluk" : "Düzenleme modu kapandı");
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
        if (!closed.empty()) ImGui::TextColored(ImVec4(0.94f, 0.27f, 0.27f, 1.f), "✕ %zu kapalı", closed.size());
        else ImGui::TextDisabled("kapalı yok");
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
        if (st.batch_total > 0) {
            ImGui::SameLine();
            ImGui::TextDisabled("%d/%d", st.batch_done, st.batch_total);
        }
        ImGui::SameLine();
        ImGui::Checkbox("Etiketler", &st.show_labels);
        ImGui::SameLine();
        ImGui::Checkbox("Yoğunluk", &st.show_congestion);
        ImGui::End();

        // ---- Hover ipucu ----
        if (schematic && !ImGui::GetIO().WantCaptureMouse) {
            if (map.hover_stop() >= 0) {
                const Stop& s = net.stops[map.hover_stop()];
                ImGui::SetTooltip("%s\n%s · %zu hat · tıkla: başlangıç/varış seç", s.name.c_str(), s.district.c_str(), net.stop_lines[map.hover_stop()].size());
            } else if (map.hover_ride() >= 0) {
                const RideEdge& re = net.rides[map.hover_ride()];
                ImGui::SetTooltip("%s: %s ↔ %s\n%.0f dk · yoğunluk %d%s", net.lines[re.line].id.c_str(),
                                  net.stops[re.from_stop].name.c_str(), net.stops[re.to_stop].name.c_str(),
                                  net.eff_time(map.hover_ride()), net.congestion_of_ride(map.hover_ride()),
                                  re.closed ? " · KAPALI" : "");
            }
        }

        // ---- Bildirimler (toast) ----
        float ty = win_h - kBottomH - 40;
        for (std::size_t i = st.toasts.size(); i-- > 0;) {
            const Toast& t = st.toasts[i];
            ImGui::SetNextWindowPos(ImVec2(12, ty), ImGuiCond_Always);
            ImGui::SetNextWindowBgAlpha(std::min(0.92f, t.ttl));
            ImGui::Begin(("##toast" + std::to_string(i)).c_str(), nullptr, ImGuiWindowFlags_NoDecoration | ImGuiWindowFlags_AlwaysAutoResize | ImGuiWindowFlags_NoSavedSettings | ImGuiWindowFlags_NoFocusOnAppearing | ImGuiWindowFlags_NoNav);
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
