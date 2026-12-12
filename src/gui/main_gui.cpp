// ============================================================================
// RotaİST — gui/main_gui.cpp
// TEK ana GUI: tek pencere, tek ImGui bağlamı, tek olay döngüsü, tek GuiState.
// Demo (46 durak / 9 hat) ve gerçek MVP aynı RouteProvider sözleşmesi ve
// aynı RouteResult modeli üzerinden çalışır.
//
// Çalıştırma:
//   rotaist-gui                 → gerçek MVP (veri geçerliyse), OSM harita
//   rotaist-gui --real          → gerçek MVP
//   rotaist-gui --full          → tüm İstanbul çok modlu ağı (22.737 durak)
//   rotaist-gui --full --full-example → tam ağ + Esenler→Göztepe örneği
//   rotaist-gui --demo          → akademik demo ağı + Levent→Kadıköy örneği
//   rotaist-gui --real --demo   → gerçek MVP + Esenler→Göztepe örneği
//   rotaist-gui --schematic     → demo/şematik görünüm (demo verisi gerekir)
//   --offline / --tile-url / --tile-cache / --screenshot / --frames ...
// ============================================================================
#include "map_view.hpp"
#include "unified_map.hpp"
#include "real_gui.hpp"
#include "map/osm_map.hpp"
#include "map/full_markers.hpp"
#include "route_dates.hpp"
#include "startup.hpp"
#include "self_test.hpp"
#include "nlohmann/json.hpp"
#include "../io/loader.hpp"
#include "../service/planner.hpp"
#include "../service/editor.hpp"
#include "../service/batch.hpp"
#include "../service/search.hpp"
#include "../app/demo_provider.hpp"
#include "../app/transit_provider.hpp"
#include "../app/full_provider.hpp"
#include "../app/unified_search.hpp"
#include "../places/place_index.hpp"
#include "../transit/network.hpp"
#include "../core/types.hpp"
#include "imgui.h"
#include "imgui_internal.h"
#include "imgui-SFML.h"
#include <SFML/Graphics.hpp>
#include <algorithm>
#include <chrono>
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

const float kBottomH = 56.f;
// Anlamlı en küçük pencere: arama alanları, harita ve güzergâh birlikte
// kullanılabilir kalır. Daha küçük boyut kabul edilmez.
const int kMinWinW = 900;
const int kMinWinH = 620;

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

bool hex_color_im(const std::string& hex, ImVec4& out) {
    if (hex.size() != 7 || hex[0] != '#') return false;
    auto h2 = [](char c) {
        if (c >= '0' && c <= '9') return c - '0';
        if (c >= 'a' && c <= 'f') return c - 'a' + 10;
        if (c >= 'A' && c <= 'F') return c - 'A' + 10;
        return -1;
    };
    int v[6];
    for (int i = 0; i < 6; ++i) {
        v[i] = h2(hex[i + 1]);
        if (v[i] < 0) return false;
    }
    out = ImVec4((v[0] * 16 + v[1]) / 255.f, (v[2] * 16 + v[3]) / 255.f,
                 (v[4] * 16 + v[5]) / 255.f, 1.f);
    return true;
}

ImVec4 line_color_im(const Network& net, const std::string& id) {
    int li = net.line_index(id);
    if (li >= 0) {
        ImVec4 c;
        if (hex_color_im(net.lines[li].color, c)) return c;
    }
    if (id == "M1B" || id == "M1A") return ImVec4(0.90f, 0.19f, 0.20f, 1.f);
    if (id == "M4") return ImVec4(0.91f, 0.18f, 0.47f, 1.f);
    if (id == "M7") return ImVec4(0.47f, 0.25f, 0.75f, 1.f);
    if (id == "B1") return ImVec4(0.00f, 0.47f, 0.71f, 1.f);
    return ImVec4(0.70f, 0.72f, 0.75f, 1.f);
}

// Bacağın kendi kaynaklı rengi varsa o kullanılır (tam ağ); yoksa demo
// ağının hat rengine, o da yoksa moda göre varsayılana düşülür.
ImVec4 leg_color_im(const Network& net, const app::RouteLeg& leg) {
    ImVec4 c;
    if (hex_color_im(leg.color, c)) return c;
    return line_color_im(net, leg.line);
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

// İlçe boşsa baştaki " · " ayırıcısını yazma (tam ağda district boş).
std::string place_meta(const app::PlaceInfo& p) {
    const std::string lines = place_lines(p);
    if (p.district.empty()) return lines;
    if (lines.empty()) return p.district;
    return p.district + " · " + lines;
}

struct SearchField {
    char buf[256] = "";
    bool open = false;
    int highlight = 0;
    int expanded_group = -1;      // aynı adlı durak grubu açık mı
    std::vector<app::UnifiedEntry> hits;
    std::string suggestion;        // "Bunu mu demek istediniz?"
    ImVec2 input_min{0, 0}, input_max{0, 0};
    ImVec2 popup_min{0, 0}, popup_max{0, 0};
};

std::string entry_short_lines(const app::UnifiedEntry& e) {
    std::string s;
    for (std::size_t i = 0; i < e.lines.size() && i < 3; ++i) {
        if (!s.empty()) s += " · ";
        s += e.lines[i];
    }
    if (e.line_overflow > 0) s += " · +" + std::to_string(e.line_overflow) + " hat";
    return s;
}

const char* entry_icon(const app::UnifiedEntry& e) {
    if (e.kind == app::UnifiedEntry::Kind::Stop) {
        if (e.category == "Metro") return "M";
        if (e.category == "Marmaray") return "M";
        if (e.category == "Metrobüs") return "MB";
        if (e.category == "Tramvay") return "T";
        if (e.category == "Vapur") return "V";
        if (e.category == "Otobüs") return "B";
        return "D";
    }
    if (e.kind == app::UnifiedEntry::Kind::Address) return "A";
    if (e.kind == app::UnifiedEntry::Kind::Street) return "S";
    if (e.kind == app::UnifiedEntry::Kind::District) return "İ";
    return "P";
}

} // namespace

int main(int argc, char** argv) {
    std::string data = "data", screenshot;
    int frames = 0, win_w = 1280, win_h = 800;
    bool want_demo = false, want_real = false, schematic = false;
    bool want_full = false, full_example = false;
    bool headless = false, demo_card = false, self_test = false;
    std::string demo_typing, search_query, from_query, to_query;
    std::string from_name = "Harita noktası", to_name = "Harita noktası";
    double from_lat = 0, from_lon = 0, to_lat = 0, to_lon = 0;
    bool has_from_point = false, has_to_point = false;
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
        else if (a == "--full") want_full = true;
        else if (a == "--full-example") { want_full = true; full_example = true; }
        else if (a == "--schematic") { schematic = true; want_demo = true; }
        else if (a == "--demo-card") demo_card = true;
        else if (a == "--demo-typing" && i + 1 < argc) demo_typing = std::string(argv[++i]);
        // Otomatik görsel doğrulama: arama popup'ı ve konumdan konuma rota.
        else if (a == "--search" && i + 1 < argc) search_query = std::string(argv[++i]);
        else if (a == "--from-query" && i + 1 < argc) from_query = std::string(argv[++i]);
        else if (a == "--to-query" && i + 1 < argc) to_query = std::string(argv[++i]);
        else if (a == "--from-name" && i + 1 < argc) from_name = std::string(argv[++i]);
        else if (a == "--to-name" && i + 1 < argc) to_name = std::string(argv[++i]);
        else if (a == "--from-point" && i + 1 < argc) {
            std::string v = argv[++i];
            const std::size_t c = v.find(',');
            if (c != std::string::npos) {
                from_lat = std::stod(v.substr(0, c));
                from_lon = std::stod(v.substr(c + 1));
                has_from_point = true;
            }
        }
        else if (a == "--to-point" && i + 1 < argc) {
            std::string v = argv[++i];
            const std::size_t c = v.find(',');
            if (c != std::string::npos) {
                to_lat = std::stod(v.substr(0, c));
                to_lon = std::stod(v.substr(c + 1));
                has_to_point = true;
            }
        }
        else if (a == "--headless") headless = true;
        else if (a == "--self-test") self_test = true;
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

    // Çevrimdışı OSM yer/adres indeksi. Yoksa durak araması çalışmaya devam
    // eder; yalnız yer/adres sonuçları görünmez ve durum açıkça yazılır.
    places::PlaceIndex place_index;
    std::string places_error;
    const auto t_places = std::chrono::steady_clock::now();
    const bool places_ready = place_index.load(data + "/places/places.tsv", &places_error);
    if (places_ready) {
        std::string districts_error;
        place_index.load_stop_districts(data + "/places/stop_districts.tsv", &districts_error);
    }
    const double places_load_ms = std::chrono::duration<double, std::milli>(
                                     std::chrono::steady_clock::now() - t_places).count();
    std::cout << "Yer/adres indeksi: " << place_index.size() << " kayıt, "
              << places_load_ms << " ms"
              << (places_ready ? "" : " (yok)") << "\n";
    if (!places_ready && !places_error.empty())
        std::cerr << places_error << "\n";

    // Tam İstanbul ağı: 22.737 durak / 1.192 hat. Yüklenemezse profil
    // kullanılamaz kalır ve hata açıkça gösterilir (sessiz demo düşüşü yok).
    transit::Network full_net;
    std::string full_error;
    bool full_ready = false;
    try {
        full_net = transit::Network::load(data + "/network/network.json", &full_error);
        full_ready = full_net.ready();
        if (!full_ready && full_error.empty())
            full_error = "Ağ hazır değil (durak/hat/desen eksik).";
    } catch (const std::exception& e) {
        full_error = e.what();
    }
    std::unique_ptr<app::FullRouteProvider> full;
    if (full_ready)
        full = std::make_unique<app::FullRouteProvider>(full_net, full_error,
                                                        places_ready ? &place_index : nullptr);

    if (!demo && !real && !full) {
        std::cerr << "Ne demo, ne gerçek MVP, ne tam ağ verisi yüklendi. Son hata: "
                  << (full_error.empty() ? real_error : full_error) << "\n";
        return 1;
    }

    // Pencere açmadan gerçek olay yolunu sınayan öz-test.
    if (self_test) {
        if (!full) {
            std::cerr << "Öz-test için tam ağ gerekli: " << full_error << "\n";
            return 1;
        }
        return run_self_test(full_net, *full, find_asset("DejaVuSans.ttf"));
    }

    // Ana kullanım profili Tüm İstanbul'dur. Açık bayraklar bunu geçersiz kılar.
    app::Profile initial = choose_initial_profile(full_ready, real_ready, demo_ready);
    if (want_demo && demo) initial = app::Profile::Demo;
    if (want_real && real) initial = app::Profile::Real;
    if (want_real && !real)
        std::cerr << "Gerçek MVP verisi yüklenemedi; seçili profil korunuyor. " << real_error << "\n";
    if (want_full && full) initial = app::Profile::Full;
    if (want_full && !full)
        std::cerr << "Tüm İstanbul ağı yüklenemedi: " << full_error << "\n";

    win_w = std::max(kMinWinW, win_w);
    win_h = std::max(kMinWinH, win_h);
    // Pencere başlığı yalnız "RotaİST". SFML 2.6, std::string başlığı yerel kod
    // sayfası sanır ve Türkçe İ bozulur; başlık UTF-8'den sf::String olarak
    // kurulur, Windows başlık çubuğuna UTF-16 ile yazılır.
    const std::string window_title_utf8 = "RotaİST";
    sf::RenderWindow window(
        sf::VideoMode(win_w, win_h),
        sf::String::fromUtf8(window_title_utf8.begin(), window_title_utf8.end()),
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
    if (!full)
        st.toast("Tüm İstanbul ağı yüklenemedi: " +
                     (full_error.empty() ? std::string("veri yok") : full_error) +
                     " — diğer profiller kullanılabilir.", true);

    // Profil -> sağlayıcı eşlemesi tek yerde; GUI başka yerde tip seçmez.
    auto provider_for = [&](app::Profile p) -> app::RouteProvider* {
        switch (p) {
            case app::Profile::Full: return full.get();
            case app::Profile::Real: return real.get();
            case app::Profile::Demo: return demo.get();
        }
        return nullptr;
    };
    app::RouteProvider* provider = provider_for(initial);
    app::SearchCategory search_cat = app::SearchCategory::All;

    MapView schematic_map(net, sf_font);
    OsmMap osm(tile_config, sf_font);
    UnifiedMap umap(schematic_map, osm);
    umap.set_style(initial == app::Profile::Demo ? MapStyle::Schematic : MapStyle::Osm);

    // OSM ağ katmanı: yalnız doğrulanmış gerçek MVP kenarları. Tam ağın 22.737
    // durağı her karede marker olarak çizilmez; tam profilde harita rota
    // overlay'ini, rota duraklarını ve aktarma noktalarını gösterir.
    std::vector<OsmStation> real_stations;
    std::vector<OsmLine> real_lines;
    if (real) {
        for (std::size_t i = 0; i < graph.stations.size(); ++i) {
            const transit::Station& s = graph.stations[i];
            real_stations.push_back(OsmStation{static_cast<int>(i), s.id, s.name, s.line,
                                               geo::world_from_wgs84(s.point)});
        }
        for (const transit::Edge& e : graph.edges) {
            if (e.kind != "ride" || e.shape.size() < 2) continue;
            OsmLine line;
            line.id = e.line;
            line.mode = graph.stations[e.from].mode;
            for (const geo::GeoPoint& p : e.shape) line.points.push_back(geo::world_from_wgs84(p));
            real_lines.push_back(std::move(line));
        }
    }
    // Tam ağın 22.737 durağı için hafif marker katmanı (isim kopyası yok).
    std::vector<StopMarker> full_markers;
    if (full) full_markers = build_full_markers(full_net);

    if (initial == app::Profile::Real) osm.set_network(real_stations, real_lines);
    else if (initial == app::Profile::Full) osm.set_stop_markers(full_markers);

    NetworkEditor ed(net);
    StopSearchService demo_search(net);
    SearchField from_field, to_field;
    int focus_request = 0;
    float itinerary_height = 220.f;
    // Sonuç yokken alt panel boş alan kaplamaz; rota gelince açılır.
    bool itinerary_expanded = false;
    // Sağ panel genişliği pencereye uyumludur ve ayırıcıdan sürüklenebilir.
    float panel_w = std::clamp((float)win_w * 0.34f, 330.f, 460.f);
    bool show_layers = false;
    std::uint32_t map_mode_mask = kAllTransitModes;
    bool point_pending = false;
    double pending_lat = 0, pending_lon = 0;

    auto drop_result = [&]() {
        st.clear_result();
        umap.set_current(nullptr);
        umap.clear_overlay();
        umap.set_selected_leg(-1);
    };

    auto endpoint_of = [&](bool origin) {
        app::RouteEndpoint e;
        if (origin && st.origin >= 0) {
            e.place = st.origin;
            e.label = st.origin_label.empty() ? st.from_text : st.origin_label;
        } else if (!origin && st.dest >= 0) {
            e.place = st.dest;
            e.label = st.dest_label.empty() ? st.to_text : st.dest_label;
        } else if (origin && st.origin_has_point) {
            e.has_point = true;
            e.lat = st.origin_lat;
            e.lon = st.origin_lon;
            e.label = st.origin_label;
            e.district = st.origin_district;
        } else if (!origin && st.dest_has_point) {
            e.has_point = true;
            e.lat = st.dest_lat;
            e.lon = st.dest_lon;
            e.label = st.dest_label;
            e.district = st.dest_district;
        }
        return e;
    };

    auto recompute = [&](bool focus) {
        // Başarısız istek eski rotayı haritada ve panelde bırakmaz.
        auto fail = [&](const std::string& msg) {
            st.toast(msg, true);
            drop_result();
            osm.set_selected_stops(st.origin, st.dest);
        };
        const std::string blocker = st.compute_blocker();
        if (!blocker.empty()) { fail(blocker); return; }
        if (!provider->ready()) { fail(provider->error()); return; }
        // Hizmet deseni olmayan durakta graf araması yapılmaz.
        if ((st.origin >= 0 && !provider->routable_place(st.origin)) ||
            (st.dest >= 0 && !provider->routable_place(st.dest))) {
            fail("Bu durak kaydında kullanılabilir servis deseni bulunamadı; "
                 "bu nedenle rota hesaplanamıyor. Başka bir durak seçin.");
            return;
        }
        if (!provider->supports_mode(st.mode)) {
            fail("Bu profil bu rota modunu desteklemiyor.");
            return;
        }
        if (st.profile == app::Profile::Demo) {
            net.set_hour(st.hour);
            net.config.balanced = Weights{st.alpha, st.beta, st.gamma};
        }
        // Tüm İstanbul: tarih/saat yalnız geçerli ISO tarihle uygulanır.
        if (st.profile == app::Profile::Full && st.use_datetime &&
            !valid_iso_date(st.service_date)) {
            fail("Hizmet günü geçersiz — YYYY-MM-DD biçiminde girin.");
            return;
        }
        app::RouteOptions options;
        options.mode = st.mode;
        options.depart = (st.profile == app::Profile::Demo && st.timed)
                             ? (st.hour >= 0 ? st.hour : 480)
                             : ((st.profile == app::Profile::Full && st.use_datetime)
                                    ? (st.depart_min >= 0 ? st.depart_min : 480)
                                    : -1);
        options.weights = Weights{st.alpha, st.beta, st.gamma};
        options.alternatives = 3;
        if (st.profile == app::Profile::Full && st.use_datetime)
            options.service_date = st.service_date;
        st.routes = provider->routes_endpoints(endpoint_of(true), endpoint_of(false), options);
        st.has_result = true;
        if (!st.routes.empty() && st.routes.front().found) itinerary_expanded = true;
        st.result_stale = false;
        st.selected_route = 0;
        st.selected_leg = -1;
        if (st.profile == app::Profile::Demo) {
            if (st.origin >= 0 && st.origin < static_cast<int>(net.stops.size()))
                net.name_trie.record_usage(net.stops[st.origin].name);
            if (st.dest >= 0 && st.dest < static_cast<int>(net.stops.size()))
                net.name_trie.record_usage(net.stops[st.dest].name);
        }
        osm.set_selected_stops(st.origin, st.dest);
        const app::RouteResult* r = st.current();
        umap.set_current(r);   // nullptr da yazılır; eski işaretçi kalmaz.
        if (r && r->found) {
            umap.set_overlay(r->overlay);
            umap.set_selected_leg(-1);
            if (focus) umap.focus_route(r->overlay);
        } else {
            umap.set_selected_leg(-1);
            umap.clear_overlay();
        }
    };

    auto refresh_point_pin = [&]() {
        if (st.origin_has_point)
            umap.set_selected_point(true, st.origin_lat, st.origin_lon, st.origin_label);
        else if (st.dest_has_point)
            umap.set_selected_point(true, st.dest_lat, st.dest_lon, st.dest_label);
        else
            umap.set_selected_point(false, 0, 0, "");
    };

    auto run_search = [&](const std::string& text, SearchField& f) {
        f.hits.clear();
        f.suggestion.clear();
        f.expanded_group = -1;
        if (text.empty()) return;
        app::UnifiedSearch us(*provider, places_ready ? &place_index : nullptr);
        app::UnifiedResults r = us.query(text, search_cat, 20);
        f.hits = std::move(r.entries);
        f.suggestion = std::move(r.suggestion);
    };

    auto pick = [&](SearchField& f, const app::UnifiedEntry& e, bool is_origin) {
        if (e.is_stop_record()) {
            if (e.stop < 0 || e.stop >= provider->place_count()) return;
            const app::PlaceInfo p = provider->place(e.stop);
            std::snprintf(f.buf, sizeof(f.buf), "%s", p.name.c_str());
            if (is_origin) st.select_origin(e.stop, p.name);
            else st.select_dest(e.stop, p.name);
            if (!p.routable)
                st.toast("\"" + p.name + "\" kaydında kullanılabilir servis deseni bulunamadı; "
                         "bu nedenle rota hesaplanamıyor.", true);
            if (st.profile == app::Profile::Demo) net.name_trie.record_usage(p.name);
        } else {
            const std::string label = e.title.empty() ? std::string("Haritadan seçilen konum") : e.title;
            std::snprintf(f.buf, sizeof(f.buf), "%s", label.c_str());
            if (is_origin) st.select_origin_point(e.lat, e.lon, label, e.district);
            else st.select_dest_point(e.lat, e.lon, label, e.district);
            umap.focus_point(e.lat, e.lon, 15.5);
            umap.set_selected_point(true, e.lat, e.lon, label);
        }
        st.pending_place = -1;
        osm.set_selected_stops(st.origin, st.dest);
        refresh_point_pin();
        drop_result();
        f.open = false;
        ImGui::ClearActiveID();
    };

    auto select_route = [&](int index) {
        if (index < 0 || index >= static_cast<int>(st.routes.size())) return;
        st.selected_route = index;
        st.selected_leg = -1;
        const app::RouteResult* r = st.current();
        umap.set_current(r);
        if (r && r->found) {
            umap.set_overlay(r->overlay);
            umap.set_selected_leg(-1);
            umap.focus_route(r->overlay);
        } else {
            umap.set_selected_leg(-1);
            umap.clear_overlay();
        }
        osm.set_selected_stops(st.origin, st.dest);
    };

    // ---- Başlangıç örnekleri ----
    if (initial == app::Profile::Full && full_example) {
        // Kaynak veride gerçekten bulunan iki durak: Esenler (M1B) ve Göztepe (M4).
        const int f = full_net.find_stop("METRO:M-M1B-S-H-I-05");
        const int t = full_net.find_stop("METRO:M-M04-S-H-I-05");
        if (f >= 0 && t >= 0) {
            const app::PlaceInfo pf = provider->place(f), pt = provider->place(t);
            st.select_origin(f, pf.name);
            st.select_dest(t, pt.name);
            std::snprintf(from_field.buf, sizeof(from_field.buf), "%s", pf.name.c_str());
            std::snprintf(to_field.buf, sizeof(to_field.buf), "%s", pt.name.c_str());
            recompute(true);
            st.toast("Tam ağ örneği: Esenler → Göztepe (M1B + M4)");
        } else {
            st.toast("Tam ağ örneği için duraklar bulunamadı.", true);
        }
    } else if (initial == app::Profile::Real && want_real && want_demo) {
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
        {
            app::UnifiedSearch us(*provider, places_ready ? &place_index : nullptr);
            app::UnifiedResults r = us.query(from_field.buf, search_cat, 20);
            from_field.hits = std::move(r.entries);
            from_field.suggestion = std::move(r.suggestion);
        }
        from_field.highlight = 0;
        from_field.open = true;
        focus_request = 1;
        schematic_map.close_card();
    }
    // Otomatik görsel doğrulama: arama popup'ı ve konumdan konuma rota.
    if (!search_query.empty() && provider) {
        std::snprintf(from_field.buf, sizeof(from_field.buf), "%s", search_query.c_str());
        st.edit_origin_text(from_field.buf);
        app::UnifiedSearch us(*provider, places_ready ? &place_index : nullptr);
        app::UnifiedResults r = us.query(from_field.buf, search_cat, 20);
        from_field.hits = std::move(r.entries);
        from_field.suggestion = std::move(r.suggestion);
        from_field.highlight = 0;
        from_field.open = true;
        focus_request = 1;
        schematic_map.close_card();
    }
    auto resolve_text_endpoint = [&](const std::string& q, bool origin) {
        if (q.empty()) return;
        int picked = -1;
        std::string label = q;
        for (const app::SearchHit& h : provider->search(q, 10)) {
            if (!h.routable) continue;
            picked = h.place;
            label = provider->place(h.place).name;
            break;
        }
        if (picked < 0) return;
        SearchField& f = origin ? from_field : to_field;
        std::snprintf(f.buf, sizeof(f.buf), "%s", label.c_str());
        if (origin) st.select_origin(picked, label);
        else st.select_dest(picked, label);
    };
    resolve_text_endpoint(from_query, true);
    resolve_text_endpoint(to_query, false);
    if (has_from_point) {
        st.select_origin_point(from_lat, from_lon, from_name);
        std::snprintf(from_field.buf, sizeof(from_field.buf), "%s", from_name.c_str());
    }
    if (has_to_point) {
        st.select_dest_point(to_lat, to_lon, to_name);
        std::snprintf(to_field.buf, sizeof(to_field.buf), "%s", to_name.c_str());
    }
    if (!from_query.empty() || !to_query.empty() || has_from_point || has_to_point) {
        if (has_from_point || has_to_point)
            umap.focus_point(has_from_point ? from_lat : to_lat, has_from_point ? from_lon : to_lon, 12.5);
        recompute(true);
    }
    if (demo_card && demo) {
        int s = demo_search.resolve_exact("Kadıköy");
        if (s >= 0) schematic_map.open_card_for(s);
    }

    float map_height = std::max(1.f, (float)win_h - kBottomH - itinerary_height);
    float map_width = std::max(1.f, (float)win_w - panel_w);
    umap.set_rect(0, 0, map_width, map_height);
    if (initial != app::Profile::Demo) {
        // Başlangıç örneği hesaplandıysa kadraj rotaya sığdırılır; yoksa İstanbul.
        const app::RouteResult* r = st.current();
        if (r && r->found) umap.focus_route(r->overlay);
        else osm.reset();
    } else {
        schematic_map.fit();
    }

    sf::Clock clock;
    sf::Clock draw_clock;
    double draw_ms_sum = 0.0;
    int draw_samples = 0;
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
                        pick(*f, f->hits[static_cast<std::size_t>(f->highlight)], f == &from_field);
                        continue;
                    }
                }
            }
            ImGui::SFML::ProcessEvent(window, e);
            if (e.type == sf::Event::Resized) {
                win_w = std::max(kMinWinW, static_cast<int>(e.size.width));
                win_h = std::max(kMinWinH, static_cast<int>(e.size.height));
                if (static_cast<int>(e.size.width) < kMinWinW ||
                    static_cast<int>(e.size.height) < kMinWinH)
                    window.setSize(sf::Vector2u((unsigned)win_w, (unsigned)win_h));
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
                        osm.set_selected_stops(st.origin, st.dest);
                        refresh_point_pin();
                        drop_result();
                    }
                } else if (act.type == MapAction::SetDest) {
                    if (act.stop >= 0 && act.stop < provider->place_count()) {
                        const app::PlaceInfo p = provider->place(act.stop);
                        st.select_dest(act.stop, p.name);
                        std::snprintf(to_field.buf, sizeof(to_field.buf), "%s", p.name.c_str());
                        osm.set_selected_stops(st.origin, st.dest);
                        refresh_point_pin();
                        drop_result();
                    }
                } else if (act.type == MapAction::SelectLeg) {
                    // Harita -> panel: tıklanan rota bacağı panelde seçilir.
                    if (act.leg >= 0 && st.has_result && st.current()) {
                        st.select_leg(act.leg);
                        umap.set_selected_leg(act.leg);
                        st.toast("Rota bacağı seçildi: " + std::to_string(act.leg + 1));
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
                    point_pending = false;
                } else if (act.type == MapAction::PickPoint) {
                    st.pending_place = -1;
                    point_pending = true;
                    pending_lat = act.lat;
                    pending_lon = act.lon;
                    st.toast("Haritadan konum seçildi — başlangıç veya varış yapın.");
                }
            }
        }

        ImGui::SFML::Update(window, delta);
        const float panel_height = itinerary_expanded
                                       ? std::min(itinerary_height, std::max(80.f, (float)win_h - kBottomH - 180.f))
                                       : 66.f;
        panel_w = std::clamp(panel_w, 320.f, std::max(320.f, std::min(560.f, (float)win_w - 420.f)));
        map_height = std::max(1.f, (float)win_h - kBottomH - panel_height);
        map_width = std::max(1.f, (float)win_w - panel_w);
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
        draw_clock.restart();
        umap.draw(window, st);
        draw_ms_sum += draw_clock.restart().asMilliseconds();
        ++draw_samples;

        ImGui::SetNextWindowPos(ImVec2(12, 12), ImGuiCond_Always);
        ImGui::SetNextWindowBgAlpha(0.95f);
        ImGui::SetNextWindowSizeConstraints(ImVec2(50, 0), ImVec2(std::max(50.f, map_width - 24.f), 170.f));
        ImGui::Begin("##mapinfo", nullptr, ImGuiWindowFlags_NoDecoration | ImGuiWindowFlags_AlwaysAutoResize |
                     ImGuiWindowFlags_NoSavedSettings | ImGuiWindowFlags_NoFocusOnAppearing | ImGuiWindowFlags_NoNav);
        ImGui::Text("%s", app::profile_label(st.profile));
        ImGui::PushTextWrapPos(std::max(30.f, map_width - 56.f));
        // Teknik kayıt sayıları ana ekranı kaplamaz; Gelişmiş bölümünde ve alt
        // çubukta görünür. Burada yalnız ölçek/zoom bilgisi kalır.
        if (st.profile == app::Profile::Demo)
            ImGui::TextDisabled("Şematik · z%.1f", umap.zoom());
        else
            ImGui::TextDisabled("z%.1f", umap.zoom());
        ImGui::PopTextWrapPos();
        ImGui::End();

        // Zoom kontrolleri harita bilgi kutusuyla çakışmasın: sağ üst köşe.
        ImGui::SetNextWindowPos(ImVec2(std::max(12.f, map_width - 170.f), 12.f), ImGuiCond_Always);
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
        if (st.profile != app::Profile::Demo) {
            if (ImGui::Button("Katmanlar")) show_layers = !show_layers;
            if (show_layers) {
                // Kullanıcı kontrolünde sekiz tür var (Otobüs katmanı yok).
                ImGui::BeginChild("##layers", ImVec2(150.f, 250.f), true);
                struct LayerRow { const char* label; std::uint32_t bit; };
                const LayerRow rows[] = {
                    {"Metro", ModeMetro}, {"Marmaray", ModeMarmaray},
                    {"Metrobüs", ModeMetrobus}, {"Tramvay", ModeTram},
                    {"Vapur", ModeFerry}, {"Füniküler", ModeFunicular},
                    {"Teleferik", ModeCableCar}, {"Havalimanı", ModeAirportBus},
                };
                for (const LayerRow& row : rows) {
                    bool on = (map_mode_mask & row.bit) != 0;
                    if (ImGui::Checkbox(row.label, &on))
                        map_mode_mask = on ? (map_mode_mask | row.bit)
                                           : (map_mode_mask & ~row.bit);
                }
                if (ImGui::SmallButton("Tümünü aç")) map_mode_mask = kAllTransitModes;
                ImGui::EndChild();
            }
            if (st.profile == app::Profile::Real)
                ImGui::Checkbox("Ağ çizgileri", &osm.show_network);
        }
        osm.set_mode_mask(map_mode_mask);
        ImGui::End();

        // ---- Panel ayırıcısı (sürüklenebilir, saydam) ----
        // Boşluk siyah bir şerit değildir: harita panel kenarına kadar çizilir,
        // ayırıcı yalnız 1 px ince çizgi ve 5 px sürükleme alanıdır.
        ImGui::SetNextWindowPos(ImVec2(win_w - panel_w - 5.f, 0), ImGuiCond_Always);
        ImGui::SetNextWindowSize(ImVec2(5.f, map_height), ImGuiCond_Always);
        ImGui::PushStyleVar(ImGuiStyleVar_WindowPadding, ImVec2(0, 0));
        ImGui::PushStyleColor(ImGuiCol_WindowBg, ImVec4(0, 0, 0, 0));
        ImGui::PushStyleColor(ImGuiCol_Border, ImVec4(0, 0, 0, 0));
        ImGui::Begin("##splitter", nullptr, ImGuiWindowFlags_NoDecoration | ImGuiWindowFlags_NoMove |
                     ImGuiWindowFlags_NoSavedSettings | ImGuiWindowFlags_NoBringToFrontOnFocus);
        ImGui::InvisibleButton("##drag", ImVec2(5.f, std::max(1.f, map_height)));
        ImGui::GetWindowDrawList()->AddLine(
            ImVec2(win_w - panel_w - 1.f, 0.f), ImVec2(win_w - panel_w - 1.f, map_height),
            ImGui::GetColorU32(ImGuiCol_Separator), 1.f);
        if (ImGui::IsItemActive())
            panel_w = std::clamp((float)win_w - ImGui::GetIO().MousePos.x, 320.f,
                                 std::max(320.f, std::min(560.f, (float)win_w - 420.f)));
        if (ImGui::IsItemHovered() || ImGui::IsItemActive())
            ImGui::SetMouseCursor(ImGuiMouseCursor_ResizeEW);
        ImGui::End();
        ImGui::PopStyleColor(2);
        ImGui::PopStyleVar();

        // ---- Sağ panel ----
        // Sol iç boşluk 12 px: metin kırpılmaz, harita ile panel arasında
        // gereksiz geniş koyu şerit oluşmaz.
        ImGui::SetNextWindowPos(ImVec2(win_w - panel_w, 0), ImGuiCond_Always);
        ImGui::SetNextWindowSize(ImVec2(panel_w, map_height), ImGuiCond_Always);
        ImGui::PushStyleVar(ImGuiStyleVar_WindowPadding, ImVec2(12, 14));
        ImGui::Begin("Rota Planla", nullptr, ImGuiWindowFlags_NoTitleBar | ImGuiWindowFlags_NoCollapse |
                     ImGuiWindowFlags_NoResize | ImGuiWindowFlags_NoMove | ImGuiWindowFlags_NoSavedSettings |
                     ImGuiWindowFlags_AlwaysVerticalScrollbar | ImGuiWindowFlags_NoBringToFrontOnFocus);

        ImGui::PushFont(font_title);
        ImGui::Text("Rota Planla");
        ImGui::PopFont();

        // Profil seçici kullanıcı arayüzünde yok: normal kullanım her zaman
        // Tüm İstanbul. Diğer sağlayıcılar CLI bayraklarıyla korunur.
        if (!full)
            ImGui::TextColored(ImVec4(0.94f, 0.27f, 0.27f, 1.f),
                               "Tüm İstanbul ağı kullanılamıyor: %s",
                               full_error.empty() ? "veri yok" : full_error.c_str());
        ImGui::Spacing();

        // Ortak arama alanları: durak + OSM yer/adres aynı akıllı arama.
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
            if (ImGui::SmallButton("✕")) {
                f.buf[0] = '\0';
                changed = true;
                if (is_origin) st.edit_origin_text(""); else st.edit_dest_text("");
                drop_result();
            }
            if (changed) {
                if (is_origin) st.edit_origin_text(f.buf); else st.edit_dest_text(f.buf);
                run_search(f.buf, f);
                f.highlight = 0;
                f.open = f.buf[0] != '\0' && active;
                if (f.open) (is_origin ? to_field : from_field).open = false;
                drop_result();
            }
            if (active) {
                if (ImGui::IsKeyPressed(ImGuiKey_Tab)) focus_request = is_origin ? 2 : 1;
                if (f.open) {
                    if (ImGui::IsKeyPressed(ImGuiKey_UpArrow) && !f.hits.empty())
                        f.highlight = (f.highlight - 1 + (int)f.hits.size()) % (int)f.hits.size();
                    else if (ImGui::IsKeyPressed(ImGuiKey_DownArrow) && !f.hits.empty())
                        f.highlight = (f.highlight + 1) % (int)f.hits.size();
                    else if (ImGui::IsKeyPressed(ImGuiKey_Enter) || ImGui::IsKeyPressed(ImGuiKey_KeypadEnter)) {
                        if (!f.hits.empty()) {
                            const app::UnifiedEntry& e = f.hits[static_cast<std::size_t>(f.highlight)];
                            if (e.group_count > 1 && f.expanded_group != f.highlight)
                                f.expanded_group = f.highlight;   // grup üyeleri açılır
                            else
                                pick(f, e, is_origin);
                        } else if (st.can_compute()) {
                            recompute(true);
                        }
                    } else if (ImGui::IsKeyPressed(ImGuiKey_Escape)) {
                        f.open = false;
                    }
                } else if (ImGui::IsKeyPressed(ImGuiKey_Enter) || ImGui::IsKeyPressed(ImGuiKey_KeypadEnter)) {
                    if (st.can_compute()) recompute(true);
                }
            }
            // Seçili uç: gerçek durak veya konum.
            if ((is_origin ? st.origin_ready() : st.dest_ready())) {
                if (is_origin ? st.origin_has_point : st.dest_has_point) {
                    const std::string& lbl = is_origin ? st.origin_label : st.dest_label;
                    const std::string& dist = is_origin ? st.origin_district : st.dest_district;
                    ImGui::TextColored(ImVec4(0.96f, 0.62f, 0.04f, 1.f), "◉ %s", lbl.c_str());
                    ImGui::TextDisabled("%s%s", dist.empty() ? "Haritadan seçilen konum" : dist.c_str(),
                                        " · yürüme bağlantısı tahmini");
                } else {
                    const int sel = is_origin ? st.origin : st.dest;
                    if (sel >= 0 && sel < provider->place_count()) {
                        const app::PlaceInfo p = provider->place(sel);
                        const ImVec4 sel_color = p.routable ? ImVec4(0.13f, 0.78f, 0.37f, 1.f)
                                                            : ImVec4(0.94f, 0.45f, 0.27f, 1.f);
                        ImGui::PushTextWrapPos(ImGui::GetCursorPosX() + ImGui::GetContentRegionAvail().x);
                        ImGui::TextColored(sel_color, "%s %s", p.routable ? "✓" : "⚠", p.name.c_str());
                        if (p.routable) {
                            const std::string meta = place_meta(p);
                            if (!meta.empty()) ImGui::TextDisabled("%s", meta.c_str());
                        } else {
                            ImGui::TextDisabled("kullanılabilir servis deseni yok — rotalanamaz");
                        }
                        ImGui::PopTextWrapPos();
                    }
                }
            } else if (f.buf[0] != '\0') {
                ImGui::TextDisabled("Seçim yok — listeden seçin (↑↓ + Enter)");
            }
            ImGui::PopID();
        };

        // Kategori düğmeleri yok: birleşik arama her zaman bütün kategorilerde
        // çalışır (SearchCategory::All).
        draw_field(from_field, "NEREDEN", true);
        if (ImGui::Button("⇅ Başlangıç ⇄ Varış")) {
            st.swap_selection();
            std::snprintf(from_field.buf, sizeof(from_field.buf), "%s", st.from_text.c_str());
            std::snprintf(to_field.buf, sizeof(to_field.buf), "%s", st.to_text.c_str());
            from_field.open = to_field.open = false;
        }
        draw_field(to_field, "NEREYE", false);
        ImGui::Spacing();

        // Tarih ve kalkış saati arayüzü yok: rota tarihsiz yaklaşık planlanır.
        // Arka plandaki tarih/takvim/sefer kodu (route_dates.hpp, service_date,
        // sağlayıcı schedule_note) test ve CLI için korunur.

        // Panel üç profilde de aynı ortak sözleşmeyi kullanır: rota modu
        // düğmeleri ve "Rota Bul" arama alanlarının hemen altındadır.
        {
            const ProfilePanelAction action = draw_profile_panel(st, *provider);
            if (action.mode_changed && st.profile == app::Profile::Demo) {
                if (st.mode == QueryMode::Balanced) {
                    st.alpha = net.config.balanced.time; st.beta = net.config.balanced.transfer;
                    st.gamma = net.config.balanced.congestion;
                }
                if (st.mode == QueryMode::Comfort) {
                    st.alpha = net.config.comfort.time; st.beta = net.config.comfort.transfer;
                    st.gamma = net.config.comfort.congestion;
                }
            }
            if (action.mode_changed && st.has_result) recompute(false);
            if (action.compute) recompute(true);
        }

        // Gelişmiş görünüm: teknik sayaçlar ve veri notları varsayılan olarak
        // kapalıdır; ana ekranı doldurmaz.
        if (ImGui::CollapsingHeader("Gelişmiş görünüm ve veri")) {
            ImGui::Checkbox("Durak işaretleri", &osm.markers);
            if (st.profile != app::Profile::Demo) {
                ImGui::TextDisabled("Harita z%.1f · görünür %zu durak · %zu işaret",
                                    umap.zoom(), osm.draw_stats().filtered_stops,
                                    osm.draw_stats().drawn_markers);
            }
            ImGui::TextDisabled("Yer/adres paketi: %zu kayıt", place_index.size());
            if (!places_ready) {
                ImGui::TextColored(ImVec4(0.96f, 0.62f, 0.04f, 1.f),
                                   "Yer/adres verisi yok: durak araması çalışır, adres araması görünmez.");
            }
            const std::string quality = provider->quality_note();
            const std::string data_note = provider->data_note();
            ImGui::PushTextWrapPos(0.f);
            if (!quality.empty()) ImGui::TextDisabled("%s", quality.c_str());
            if (!data_note.empty()) ImGui::TextDisabled("%s", data_note.c_str());
            ImGui::PopTextWrapPos();
        }

        // Demo ağına özgü ek kontroller (ağırlıklar, seferli mod).
        if (st.profile == app::Profile::Demo) {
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
        }

        // Alternatif rota bacağı seçimi haritadan da yapılabilir.

        // Alternatif rotalar: süre, aktarma, yürüme ve hat özeti birlikte.
        if (st.has_result && st.routes.size() > 1) {
            ImGui::Spacing();
            ImGui::TextDisabled("Alternatif rotalar");
            for (std::size_t i = 0; i < st.routes.size(); ++i) {
                const app::RouteResult& r = st.routes[i];
                std::string lines;
                int walk_m = 0;
                for (const app::RouteLeg& leg : r.legs) {
                    if (leg.walk || leg.transfer) walk_m += leg.walk_m;
                    if (leg.walk || leg.transfer || leg.line.empty()) continue;
                    if (lines.find(leg.line) != std::string::npos) continue;
                    if (!lines.empty()) lines += " → ";
                    lines += leg.line;
                }
                std::string label;
                if (!r.found) {
                    label = "Rota " + std::to_string(i + 1) + " · bulunamadı";
                } else {
                    label = std::string(i == 0 ? "En iyi" : "Alternatif") + " · " + lines;
                    if (r.time_known) label += " · " + fmt1(known_total_time(r)) + " dk";
                    else label += " · süre bilinmiyor";
                    label += " · " + std::to_string(r.transfers) + " aktarma";
                    if (walk_m > 0) label += " · " + std::to_string(walk_m) + " m yürüme";
                    if (r.time_estimated) label += " · tahmini";
                }
                if (ImGui::Selectable(label.c_str(), static_cast<int>(i) == st.selected_route))
                    select_route(static_cast<int>(i));
            }
        }

        // Arama önerileri: iki satırlı, taşmayan kartlar; kendi kaydırması vardır.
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
            auto fit_text = [](const std::string& text, float max_w) {
                if (ImGui::CalcTextSize(text.c_str()).x <= max_w) return text;
                std::string s = text;
                while (!s.empty() && ImGui::CalcTextSize((s + "…").c_str()).x > max_w) {
                    std::size_t start = s.size() - 1;
                    while (start > 0 && (static_cast<unsigned char>(s[start]) & 0xC0) == 0x80) --start;
                    s.erase(start);
                }
                return s + "…";
            };
            const float row_h = 44.f;
            const int base_rows = static_cast<int>(f.hits.size());
            int extra = 0;
            if (f.expanded_group >= 0 && f.expanded_group < base_rows)
                extra = static_cast<int>(f.hits[static_cast<std::size_t>(f.expanded_group)].members.size());
            const float need_rows = static_cast<float>(std::max(1, base_rows) + extra + (f.suggestion.empty() ? 0 : 1));
            const float panel_w = ImGui::GetWindowSize().x;
            float w = std::min(std::max(300.f, f.input_max.x - f.input_min.x + 20.f), panel_w - 24.f);
            w = std::max(240.f, w);
            const float h = std::min(340.f, need_rows * row_h + (f.suggestion.empty() ? 0.f : 22.f) + 12.f);
            const bool up = (win_h - kBottomH - f.input_max.y) < h + 24.f && f.input_min.y > h + 24.f;
            const float x = std::clamp(f.input_min.x, 8.f, std::max(8.f, (float)win_w - w - 8.f));
            const float y = up ? std::max(8.f, f.input_min.y - h - 4.f) : f.input_max.y + 4.f;
            const ImVec2 saved_cursor = ImGui::GetCursorScreenPos();
            ImGui::SetCursorScreenPos(ImVec2(x, y));
            ImGui::PushStyleVar(ImGuiStyleVar_ChildRounding, 6.f);
            ImGui::PushStyleVar(ImGuiStyleVar_ChildBorderSize, 1.f);
            ImGui::PushStyleVar(ImGuiStyleVar_WindowPadding, ImVec2(6, 6));
            ImGui::PushStyleVar(ImGuiStyleVar_ItemSpacing, ImVec2(0, 2));
            ImGui::PushStyleColor(ImGuiCol_ChildBg, ImVec4(0.098f, 0.129f, 0.169f, 1.f));
            ImGui::PushStyleColor(ImGuiCol_Border, ImVec4(0.961f, 0.620f, 0.043f, 0.55f));
            ImGui::BeginChild(is_origin ? "##sug_from" : "##sug_to", ImVec2(w, h), true,
                              ImGuiWindowFlags_AlwaysVerticalScrollbar);
            if (f.hits.empty() && f.suggestion.empty()) {
                ImGui::TextDisabled("Eşleşen yer bulunamadı");
                ImGui::TextDisabled("Yazımı kontrol edin veya daha kısa bir ad yazın.");
            }
            for (std::size_t i = 0; i < f.hits.size(); ++i) {
                const app::UnifiedEntry& e = f.hits[i];
                const bool sel = static_cast<int>(i) == f.highlight;
                ImGui::PushID(static_cast<int>(i));
                const ImVec2 p0 = ImGui::GetCursorScreenPos();
                const float row_w = ImGui::GetContentRegionAvail().x;
                if (ImGui::Selectable("##row", sel, 0, ImVec2(row_w, row_h))) {
                    if (e.group_count > 1 && f.expanded_group != static_cast<int>(i))
                        f.expanded_group = static_cast<int>(i);
                    else
                        pick(f, e, is_origin);
                }
                if (ImGui::IsItemHovered()) f.highlight = static_cast<int>(i);
                ImDrawList* dl = ImGui::GetWindowDrawList();
                const ImVec2 badge_pos(p0.x + 6.f, p0.y + 8.f);
                const float badge_w = 22.f;
                dl->AddRectFilled(ImVec2(badge_pos.x, badge_pos.y),
                                  ImVec2(badge_pos.x + badge_w, badge_pos.y + 20.f),
                                  sel ? IM_COL32(40, 46, 54, 255) : IM_COL32(32, 70, 110, 255), 4.f);
                const char* icon = entry_icon(e);
                const ImVec2 its = ImGui::CalcTextSize(icon);
                dl->AddText(ImVec2(badge_pos.x + (badge_w - its.x) / 2, badge_pos.y + 3.f),
                            IM_COL32(235, 240, 248, 255), icon);
                const float text_x = p0.x + 6.f + badge_w + 8.f;
                const float text_w = row_w - (text_x - p0.x) - 10.f;
                const ImU32 c_name = sel ? IM_COL32(24, 28, 34, 255)
                                         : (e.routable ? IM_COL32(232, 238, 245, 255)
                                                       : IM_COL32(150, 162, 176, 255));
                const ImU32 c_sub = sel ? IM_COL32(64, 70, 78, 255) : IM_COL32(150, 162, 176, 255);
                std::string title = e.title;
                if (e.group_count > 1) title += "  (" + std::to_string(e.group_count) + ")";
                std::string sub = e.category;
                const std::string lines = entry_short_lines(e);
                if (!lines.empty()) sub += " · " + lines;
                if (!e.district.empty() && e.district != e.category) sub = e.district + " · " + sub;
                if (e.fuzzy) sub += "  ~";
                ImFont* fnt = ImGui::GetFont();
                dl->AddText(fnt, ImGui::GetFontSize(), ImVec2(text_x, p0.y + 6.f), c_name,
                            fit_text(title, text_w).c_str());
                dl->AddText(fnt, ImGui::GetFontSize() - 1.f, ImVec2(text_x, p0.y + 24.f), c_sub,
                            fit_text(sub, text_w).c_str());
                ImGui::PopID();

                if (f.expanded_group == static_cast<int>(i)) {
                    for (std::size_t m = 0; m < e.members.size(); ++m) {
                        const int si = e.members[m];
                        if (si < 0 || si >= provider->place_count()) continue;
                        const app::PlaceInfo p = provider->place(si);
                        ImGui::PushID(1000 + static_cast<int>(m));
                        std::string lbl = "    " + p.name;
                        if (!p.id.empty()) lbl += "  ·  " + p.id;
                        if (ImGui::Selectable(lbl.c_str(), false, 0, ImVec2(0, 26))) {
                            app::UnifiedEntry chosen = e;
                            chosen.stop = si;
                            chosen.title = p.name;
                            chosen.group_count = 1;
                            chosen.members.clear();
                            pick(f, chosen, is_origin);
                        }
                        ImGui::PopID();
                    }
                }
            }
            if (!f.suggestion.empty()) {
                ImGui::PushStyleColor(ImGuiCol_Text, ImVec4(0.961f, 0.620f, 0.043f, 1.f));
                if (ImGui::Selectable(("Bunu mu demek istediniz: " + f.suggestion).c_str())) {
                    std::snprintf(f.buf, sizeof(f.buf), "%s", f.suggestion.c_str());
                    if (is_origin) st.edit_origin_text(f.buf); else st.edit_dest_text(f.buf);
                    run_search(f.buf, f);
                    f.open = true;
                }
                ImGui::PopStyleColor();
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
        ImGui::PopStyleVar();

        // ---- Şematik durak kartı (yalnız demo) ----
        if (st.profile == app::Profile::Demo && umap.has_card()) {
            const StopCard& card = schematic_map.card();
            const float map_r = (float)win_w - panel_w;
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
        if (st.profile != app::Profile::Demo && st.pending_place >= 0 &&
            st.pending_place < provider->place_count()) {
            const app::PlaceInfo p = provider->place(st.pending_place);
            ImGui::SetNextWindowPos(ImVec2(12, 190), ImGuiCond_Always);
            ImGui::SetNextWindowBgAlpha(0.97f);
            ImGui::Begin("##osmcard", nullptr, ImGuiWindowFlags_NoTitleBar | ImGuiWindowFlags_NoResize |
                         ImGuiWindowFlags_NoMove | ImGuiWindowFlags_NoSavedSettings |
                         ImGuiWindowFlags_NoFocusOnAppearing | ImGuiWindowFlags_AlwaysAutoResize);
            ImGui::PushFont(font_title);
            ImGui::PushTextWrapPos(340.f);
            ImGui::TextWrapped("%s", p.name.c_str());
            ImGui::PopTextWrapPos();
            ImGui::PopFont();
            const std::string meta = place_meta(p);
            if (!meta.empty()) ImGui::TextDisabled("%s", meta.c_str());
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

        // ---- Haritadan seçilen koordinat kartı ----
        if (point_pending) {
            ImGui::SetNextWindowPos(ImVec2(12, 190), ImGuiCond_Always);
            ImGui::SetNextWindowBgAlpha(0.97f);
            ImGui::Begin("##pointcard", nullptr, ImGuiWindowFlags_NoTitleBar | ImGuiWindowFlags_NoResize |
                         ImGuiWindowFlags_NoMove | ImGuiWindowFlags_NoSavedSettings |
                         ImGuiWindowFlags_NoFocusOnAppearing | ImGuiWindowFlags_AlwaysAutoResize);
            ImGui::Text("Haritadan seçilen konum");
            ImGui::TextDisabled("%.5f, %.5f", pending_lat, pending_lon);
            if (ImGui::Button("Başlangıç yap")) {
                const std::string label = "Harita noktası";
                st.select_origin_point(pending_lat, pending_lon, label);
                std::snprintf(from_field.buf, sizeof(from_field.buf), "%s", label.c_str());
                refresh_point_pin();
                drop_result();
                point_pending = false;
            }
            ImGui::SameLine();
            if (ImGui::Button("Varış yap")) {
                const std::string label = "Harita noktası";
                st.select_dest_point(pending_lat, pending_lon, label);
                std::snprintf(to_field.buf, sizeof(to_field.buf), "%s", label.c_str());
                refresh_point_pin();
                drop_result();
                point_pending = false;
            }
            ImGui::SameLine();
            if (ImGui::SmallButton("✕")) point_pending = false;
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
                    // Yatay kaydırma çubuğu olan child'da açık wrap konumu gerekir;
                    // yoksa uzun süre/veri notu sağ kenarda kesilir.
                    ImGui::PushTextWrapPos(0.f);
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
                    ImGui::PopTextWrapPos();
                    if (st.result_stale)
                        ImGui::TextColored(ImVec4(0.961f, 0.620f, 0.043f, 1.f),
                                           "Seçim değişti — sonuç güncel değil.");
                    ImGui::Separator();
                    for (std::size_t i = 0; i < r->legs.size(); ++i) {
                        const app::RouteLeg& leg = r->legs[i];
                        ImGui::PushID((int)i);
                        std::string label;
                        if (leg.walk) {
                            label = "🚶 Yürüme · " + leg.from_name + " → " + leg.to_name;
                            if (leg.walk_m > 0) label += " · " + std::to_string(leg.walk_m) + " m";
                            label += leg.walk_distance_known ? "" : " (tahmini)";
                        } else if (leg.transfer) {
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
                        // Haritadan seçilen bacak panelde görünür alana kaydırılır.
                        if (st.leg_focus_scroll && (int)i == st.selected_leg)
                            ImGui::SetScrollHereY(0.5f);
                        if (leg.transfer) {
                            ImGui::PushStyleColor(ImGuiCol_Text, ImVec4(1.f, 0.70f, 0.25f, 1.f));
                        } else {
                            ImGui::PushStyleColor(ImGuiCol_Text, leg_color_im(net, leg));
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
                            ImGui::TextDisabled("Geometri: %s", app::leg_geometry_label(leg.geometry));
                            if (leg.time_estimated)
                                ImGui::TextDisabled("Süre tahmini (kaynaklı tarife değil).");
                        } else if (leg.walk) {
                            ImGui::PushTextWrapPos(0.f);
                            ImGui::TextDisabled("Yürüme bağlantısı tahminidir; gerçek yaya yolu değildir.");
                            ImGui::TextWrapped("%s", leg.note.c_str());
                            ImGui::PopTextWrapPos();
                        } else if (leg.transfer) {
                            ImGui::PushTextWrapPos(0.f);
                            if (leg.walk_distance_known) {
                                std::string src = "kaynak: ";
                                src += leg.walk_source.empty() ? "belirtilmemiş" : leg.walk_source;
                                ImGui::TextWrapped("Kayıtlı mesafe %d m · süre düz mesafeden tahminî · %s",
                                                   leg.walk_m, src.c_str());
                            } else {
                                ImGui::TextWrapped("Kayıtlı mesafe yok · süre/geometri tahminî");
                            }
                            if (!leg.walk_verification.empty())
                                ImGui::TextColored(ImVec4(0.96f, 0.62f, 0.04f, 1.f),
                                                   "Doğrulama: %s", leg.walk_verification.c_str());
                            ImGui::TextWrapped("%s", leg.note.c_str());
                            ImGui::PopTextWrapPos();
                        }
                        ImGui::PopID();
                    }
                    st.leg_focus_scroll = false;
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
            if (st.profile == app::Profile::Full)
                ImGui::TextDisabled("Tam ağ · 22.737 durak · geometri kaynaklı/şematik · süreler kısmen tahmini");
            else
                ImGui::TextDisabled("Gerçek MVP · süre, ücret, canlı sefer ve aktarma geometrisi yok");
            ImGui::SameLine(); ImGui::TextDisabled("|"); ImGui::SameLine();
            ImGui::Checkbox("İstasyonlar", &osm.markers);
            if (st.profile == app::Profile::Real) {
                ImGui::SameLine();
                ImGui::Checkbox("Ağ çizgileri", &osm.show_network);
            }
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
                const std::string meta = place_meta(p);
                ImGui::SetTooltip("%s\n%s", p.name.c_str(), meta.c_str());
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
            const OsmDrawStats& ds = osm.draw_stats();
            std::cout << "Harita katmanı: " << ds.visible_stops << "/" << ds.total_stops
                      << " görünür durak, " << ds.drawn_markers << " çizilen marker/küme, "
                      << ds.clusters << " küme, kümeleme=" << (ds.clustered ? "açık" : "kapalı")
                      << "\n";
            if (draw_samples > 0)
                std::cout << "Ortalama harita çizimi: " << (draw_ms_sum / draw_samples)
                          << " ms (" << draw_samples << " kare)\n";
            running = false;
        }
    }
    ImGui::SFML::Shutdown();
    return 0;
}
