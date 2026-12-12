// ============================================================================
// RotaİST — gui/self_test.cpp
// Sentetik SFML olayları gerçek OsmMap::handle_event yolundan geçirilir; bu
// \"gerçek fare\" değildir ama uygulamanın kendi olay işleyicisini sınar.
// Ölçümler: marker kurulumu, arama gecikmesi, rota süresi, bellek.
// ============================================================================
#include "self_test.hpp"
#include "map/osm_map.hpp"
#include "map/full_markers.hpp"
#include "route_dates.hpp"
#include "startup.hpp"
#include "state.hpp"

#include <algorithm>
#include <chrono>
#include <cmath>
#include <cstdio>
#include <string>
#include <vector>

#ifdef _WIN32
#include <windows.h>
#include <psapi.h>
#endif

namespace rotaist::gui {
namespace {

using Clock = std::chrono::steady_clock;

double ms_since(Clock::time_point t0) {
    return std::chrono::duration<double, std::milli>(Clock::now() - t0).count();
}

long long rss_kb() {
#ifdef _WIN32
    PROCESS_MEMORY_COUNTERS pmc{};
    if (GetProcessMemoryInfo(GetCurrentProcess(), &pmc, sizeof(pmc)))
        return static_cast<long long>(pmc.WorkingSetSize / 1024);
#endif
    return -1;
}

sf::Event press(int x, int y) {
    sf::Event e{};
    e.type = sf::Event::MouseButtonPressed;
    e.mouseButton.button = sf::Mouse::Left;
    e.mouseButton.x = x;
    e.mouseButton.y = y;
    return e;
}

sf::Event release(int x, int y) {
    sf::Event e{};
    e.type = sf::Event::MouseButtonReleased;
    e.mouseButton.button = sf::Mouse::Left;
    e.mouseButton.x = x;
    e.mouseButton.y = y;
    return e;
}

sf::Event move(int x, int y) {
    sf::Event e{};
    e.type = sf::Event::MouseMoved;
    e.mouseMove.x = x;
    e.mouseMove.y = y;
    return e;
}

} // namespace

int run_self_test(const transit::Network& net, const app::FullRouteProvider& provider,
                  const std::string& font_path) {
    int failures = 0;
    auto check = [&](bool ok, const std::string& what) {
        std::printf("[%s] %s\n", ok ? "PASS" : "FAIL", what.c_str());
        if (!ok) ++failures;
    };

    std::printf("=== RotaİST GUI öz-testi (sentetik olay yolu) ===\n");
    check(net.ready(), "tam ağ hazır");
    check(provider.ready(), "FullRouteProvider hazır");

    // Varsayılan açılış Tüm İstanbul'dur; tam ağ yoksa sırayla gerçek/demo.
    check(choose_initial_profile(true, true, true) == app::Profile::Full,
          "varsayılan profil Tüm İstanbul");
    check(choose_initial_profile(false, true, true) == app::Profile::Real,
          "tam ağ yoksa varsayılan Gerçek MVP");
    check(choose_initial_profile(false, false, true) == app::Profile::Demo,
          "yalnız demo varsa varsayılan Demo");

    const Clock::time_point t_build = Clock::now();
    std::vector<StopMarker> markers = build_full_markers(net);
    const double build_ms = ms_since(t_build);
    check(markers.size() > 20000, "marker katmanı 20 binden fazla durak (" +
                                      std::to_string(markers.size()) + ")");

    sf::Font font;
    const bool font_ok = font.loadFromFile(font_path);
    check(font_ok, "SFML font yüklendi (" + font_path + ")");
    if (!font_ok) return 1;

    TileConfig cfg;
    cfg.offline = true;
    cfg.url.clear();
    OsmMap map(cfg, font);
    map.set_rect(0, 0, 900, 600);
    map.set_stop_markers(markers);
    map.reset();

    // Bilinen iki gerçek durak: Esenler (M1B) ve Göztepe (M4).
    int from = -1, to = -1;
    for (const auto& h : provider.search("Esenler", 10)) {
        if (!h.routable) continue;
        const app::PlaceInfo p = provider.place(h.place);
        if (p.name.find("Esenler") != std::string::npos) { from = h.place; break; }
    }
    for (const auto& h : provider.search("Göztepe", 10)) {
        if (!h.routable) continue;
        const app::PlaceInfo p = provider.place(h.place);
        if (p.name.find("Göztepe") != std::string::npos) { to = h.place; break; }
    }
    if (from < 0) from = net.find_stop("METRO:M-M1B-S-H-I-05");
    if (to < 0) to = net.find_stop("METRO:M-M04-S-H-I-05");
    check(from >= 0 && to >= 0, "başlangıç ve varış durağı bulundu");
    if (from < 0 || to < 0) return 1;

    GuiState st;
    st.profile = app::Profile::Full;
    st.select_origin(from, provider.place(from).name);
    st.select_dest(to, provider.place(to).name);
    check(st.origin == from && st.dest == to && st.from_text == provider.place(from).name,
          "GuiState seçimi metin + indeksle atomik kuruldu");

    app::RouteOptions opt;
    opt.mode = QueryMode::Fast;
    opt.alternatives = 3;

    // Desensiz durak GUI'de rotalanamaz sayılır ve sağlayıcı rota üretmez.
    int unserved = -1;
    for (int i = 0; i < static_cast<int>(net.stops.size()); ++i) {
        if (net.stops[i].service_status == transit::ServiceStatus::NoServicePattern) {
            unserved = i;
            break;
        }
    }
    check(unserved >= 0 && !provider.routable_place(unserved),
          "desensiz durak rotalanamaz olarak işaretli");
    if (unserved >= 0) {
        const auto bad = provider.routes(from, unserved, opt);
        check(bad.empty() || (!bad[0].found &&
                              bad[0].error.find("servis deseni") != std::string::npos),
              "desensiz durak için uydurma rota üretilmedi");
    }

    // Aynı başlangıç/varış hesaplamayı engeller.
    {
        GuiState same;
        same.profile = app::Profile::Full;
        same.select_origin(from, provider.place(from).name);
        same.select_dest(from, provider.place(from).name);
        check(!same.can_compute() &&
                  same.compute_blocker().find("aynı") != std::string::npos,
              "aynı başlangıç/varış reddedildi");
    }
    const Clock::time_point t_route = Clock::now();
    std::vector<app::RouteResult> routes = provider.routes(from, to, opt);
    const double route_ms = ms_since(t_route);
    check(!routes.empty() && routes[0].found, "rota hesaplandı");
    if (routes.empty() || !routes[0].found) {
        std::printf("Hata: %s\n", routes.empty() ? "sonuç yok" : routes[0].error.c_str());
        return 1;
    }
    check(!routes[0].overlay.legs.empty() && !routes[0].overlay.route.empty(),
          "overlay bacak ve geometri noktaları dolu");

    st.routes = routes;
    st.has_result = true;
    st.selected_route = 0;
    st.selected_leg = -1;
    map.set_overlay(routes[0].overlay);
    map.set_selected_stops(from, to);
    check(map.fit_overlay(), "harita tüm rota geometrisine sığdırıldı");

    // Rota yoksa önceki overlay haritada kalmaz (main recompute aynı yolu çağırır).
    map.clear_overlay();
    check(map.overlay().legs.empty() && map.overlay().route.empty(),
          "rota bulunamadığında overlay temizlendi");
    map.set_overlay(routes[0].overlay);

    // Alternatif rota seçimi overlay'i değiştirmeli.
    if (routes.size() > 1) {
        st.selected_route = 1;
        map.set_overlay(routes[1].overlay);
        check(st.current() == &st.routes[1] && map.overlay().legs.size() == routes[1].overlay.legs.size(),
              "alternatif rota seçildi ve overlay güncellendi");
        st.selected_route = 0;
        map.set_overlay(routes[0].overlay);
    } else {
        std::printf("[SKIP] tek rota: alternatif seçimi denenemedi\n");
    }

    // Panel -> harita bacak seçimi.
    int ride_leg = -1;
    for (int i = 0; i < static_cast<int>(routes[0].legs.size()); ++i) {
        if (!routes[0].legs[i].transfer && !routes[0].legs[i].walk) { ride_leg = i; break; }
    }
    check(ride_leg >= 0, "sürüş bacağı bulundu");
    if (ride_leg >= 0) {
        st.select_leg(ride_leg);
        map.set_selected_leg(ride_leg);
        check(map.selected_leg() == ride_leg, "panel bacak seçimi haritaya iletildi");
    }

    // Haritadan durak tıklama (gerçek olay yolu).
    float sx = 0, sy = 0;
    const bool have_origin_screen = map.screen_position(from, sx, sy);
    check(have_origin_screen, "başlangıç durağının ekran konumu alındı");
    if (have_origin_screen) {
        int leg = -1;
        const int hit = map.handle_event(press((int)sx, (int)sy), &leg);
        const int hit2 = map.handle_event(release((int)sx, (int)sy), &leg);
        check(hit2 == from, "haritadan başlangıç durağı tıklandı (indeks " +
                                std::to_string(hit2) + ", basış " + std::to_string(hit) + ")");
    }

    // Gizli durak tıklanamaz: otobüs durağı düşük zoom'da çizilmez ve
    // tıklama aynı kuralı kullanır. Yakınlaşınca seçilebilir.
    {
        int bus = -1;
        for (int i = 0; i < static_cast<int>(net.stops.size()); ++i) {
            const auto& s = net.stops[i];
            if (s.modes.size() != 1 || s.modes.front() != "bus") continue;
            if (!net.stop_routable(i)) continue;
            bus = i;
            break;
        }
        check(bus >= 0, "otobüs durağı bulundu (gizli marker testi)");
        if (bus >= 0) {
            map.center_on(net.stops[bus].point.lat, net.stops[bus].point.lon, 11.0);
            const int hidden = map.station_at_screen(450.f, 300.f, 10.f);
            check(hidden != bus, "düşük zoom'da gizli otobüs durağı tıklanamaz");
            map.center_on(net.stops[bus].point.lat, net.stops[bus].point.lon, 15.6);
            const int shown = map.station_at_screen(450.f, 300.f, 10.f);
            check(shown == bus, "yakınlaşınca otobüs durağı seçilebilir");
            map.set_mode_mask(kAllTransitModes & ~ModeBus);
            check(map.station_at_screen(450.f, 300.f, 10.f) != bus,
                  "katman kapatılınca durak tıklanamaz");
            map.set_mode_mask(kAllTransitModes);
            map.reset();
        }
    }

    // Boş alan tıklaması seçim üretmemeli.
    {
        int leg = -1;
        map.handle_event(press(3, 597), &leg);
        const int hit = map.handle_event(release(3, 597), &leg);
        check(hit < 0 && leg < 0, "boş harita alanı tıklaması seçim üretmedi");
    }

    // Haritadan rota bacağı tıklama: kullanıcı gibi bacağa yakınlaştır.
    if (ride_leg >= 0) {
        map.focus_leg(ride_leg);
        const app::OverlayLeg& leg = routes[0].overlay.legs[ride_leg];
        bool tried = false;
        int clicked_leg = -1;
        // Durak noktasına denk gelmeyen (hat üzerinde ara) bir kesim noktası seç.
        for (std::size_t i = 1; i < leg.points.size() && clicked_leg != ride_leg; ++i) {
            float ax = 0, ay = 0, bx = 0, by = 0;
            map.screen_of_geo(leg.points[i - 1].x, leg.points[i - 1].y, ax, ay);
            map.screen_of_geo(leg.points[i].x, leg.points[i].y, bx, by);
            for (double f : {0.5, 0.35, 0.65}) {
                const int mx = (int)(ax + (bx - ax) * f);
                const int my = (int)(ay + (by - ay) * f);
                if (map.station_at_screen((float)mx, (float)my, 5.f) >= 0) continue;
                int got = -1;
                map.handle_event(press(mx, my), &got);
                map.handle_event(release(mx, my), &got);
                tried = true;
                clicked_leg = got;
                if (got == ride_leg) break;
            }
        }
        if (!tried) std::printf("[SKIP] bacağın uygun ara noktası yok\n");
        else check(clicked_leg == ride_leg,
                   "haritadan rota bacağı tıklandı (beklenen " + std::to_string(ride_leg) +
                       ", bulunan " + std::to_string(clicked_leg) + ")");
    }

    // Sürükleme (pan) gerçek olay yolundan.
    {
        const double before = map.center_x();
        map.handle_event(press(450, 300), nullptr);
        map.handle_event(move(520, 340), nullptr);
        map.handle_event(release(520, 340), nullptr);
        check(std::abs(map.center_x() - before) > 0.0, "harita sürüklendi (merkez değişti)");
    }

    // Tekerlek ile zoom.
    {
        const double before = map.zoom();
        sf::Event e{};
        e.type = sf::Event::MouseWheelScrolled;
        e.mouseWheelScroll.x = 450;
        e.mouseWheelScroll.y = 300;
        e.mouseWheelScroll.delta = 1.f;
        map.handle_event(e, nullptr);
        check(map.zoom() > before, "tekerlek ile yakınlaştırma yapıldı");
        e.mouseWheelScroll.delta = -1.f;
        map.handle_event(e, nullptr);
        check(map.zoom() <= before + 0.001, "tekerlek ile uzaklaştırma yapıldı");
    }

    // Profil değişimi: eski seçim/rota temizlenmeli.
    st.switch_profile(app::Profile::Real);
    check(st.origin == -1 && st.dest == -1 && st.routes.empty() && !st.has_result &&
              st.from_text.empty() && st.to_text.empty(),
          "profil değişiminde eski seçim, arama metni ve rota temizlendi");
    check(!st.use_datetime, "profil değişiminde tarih/saat durumu sıfırlandı");

    // Varsayılan hizmet günü bilgisayarın yerel tarihidir.
    {
        GuiState fresh;
        check(std::string(fresh.service_date) == local_today_iso(),
              "varsayılan hizmet günü yerel tarih (" + std::string(fresh.service_date) + ")");
        check(valid_iso_date(fresh.service_date), "varsayılan tarih geçerli ISO");
    }

    // Konumdan konuma rota: Forum İstanbul koordinatından gerçek durağa.
    {
        app::RouteEndpoint from_point;
        from_point.has_point = true;
        from_point.lat = 41.046867;
        from_point.lon = 28.897144;
        from_point.label = "Forum İstanbul";
        from_point.district = "Bayrampaşa";
        app::RouteEndpoint to_stop;
        to_stop.place = to;
        app::RouteOptions lo;
        lo.mode = QueryMode::Fast;
        lo.alternatives = 1;
        const auto lr = provider.routes_endpoints(from_point, to_stop, lo);
        const bool found = !lr.empty() && lr.front().found;
        check(found, "konumdan durağa rota hesaplandı");
        if (found) {
            check(lr.front().start_is_point, "başlangıç konumu rota modelinde işaretli");
            check(!lr.front().legs.empty() && lr.front().legs.front().walk,
                  "ilk bacak yürüme bağlantısı");
            check(lr.front().access_walk_m > 0, "ilk yürüme mesafesi raporlandı");
        }
    }

    // Tarih doğrulama.
    check(valid_iso_date("2024-02-29") && !valid_iso_date("2023-02-29") &&
              valid_iso_date("2026-12-08") && !valid_iso_date("2026-13-01") &&
              !valid_iso_date("08.12.2026"),
          "ISO tarih doğrulaması (artık yıl ve biçim)");
    check(iso_weekday("2026-12-08") == 1, "hafta günü hesabı (8 Aralık 2026 Salı)");

    // Tarihli rota: UI'nin service_date/depart seçimi sağlayıcıya ulaşmalı ve
    // sonuç hangi servis gününün kullanıldığını açıkça yazmalı.
    {
        // 2024 tarifesi olan bir hattın kendi durakları arasında sorgula.
        int dfrom = -1, dto = -1;
        for (const auto& p : net.patterns) {
            if (p.time_basis.find("gtfs_2024") != std::string::npos && p.stops.size() >= 3) {
                dfrom = p.stops.front();
                dto = p.stops.back();
                break;
            }
        }
        app::RouteOptions dated;
        dated.mode = QueryMode::Fast;
        dated.alternatives = 1;
        dated.service_date = "2024-12-09";
        dated.depart = 540;
        const auto rs = dfrom >= 0 ? provider.routes(dfrom, dto, dated)
                                   : std::vector<app::RouteResult>{};
        check(!rs.empty() && rs[0].found &&
                  rs[0].time_note.find("2024-12-09") != std::string::npos,
              "tarihli rota sonucu servis gününü bildiriyor");
    }

    // Arama gecikmesi.
    const Clock::time_point t_search = Clock::now();
    int searched = 0;
    for (int i = 0; i < 100; ++i) searched += static_cast<int>(provider.search("Marmaray", 10).size());
    const double search_ms = ms_since(t_search) / 100.0;
    check(searched > 0, "arama sonuç üretti");

    // Rota gecikmesi (5 tekrar).
    const Clock::time_point t_route5 = Clock::now();
    for (int i = 0; i < 5; ++i) (void)provider.routes(from, to, opt);
    const double route_avg_ms = ms_since(t_route5) / 5.0;

    // Zoom olay işleme gecikmesi (100 olay, gerçek handle_event yolu).
    const Clock::time_point t_zoom = Clock::now();
    for (int i = 0; i < 100; ++i) {
        sf::Event ze{};
        ze.type = sf::Event::MouseWheelScrolled;
        ze.mouseWheelScroll.x = 450;
        ze.mouseWheelScroll.y = 300;
        ze.mouseWheelScroll.delta = (i % 2 == 0) ? 0.1f : -0.1f;
        map.handle_event(ze, nullptr);
    }
    const double zoom_event_ms = ms_since(t_zoom) / 100.0;

    std::printf("--- Ölçümler ---\n");
    std::printf("marker kurulumu       : %.2f ms (%zu durak)\n", build_ms, markers.size());
    std::printf("arama (ortalama/100)  : %.3f ms\n", search_ms);
    std::printf("rota (ilk)            : %.2f ms\n", route_ms);
    std::printf("rota (ortalama/5)     : %.2f ms\n", route_avg_ms);
    std::printf("zoom olayı            : %.3f ms\n", zoom_event_ms);
    std::printf("süreç RSS             : %lld KB\n", rss_kb());
    std::printf("rota bacak sayısı     : %zu\n", routes[0].legs.size());
    std::printf("overlay nokta sayısı  : %zu\n", routes[0].overlay.route.size());

    std::printf("=== %s (%d hata) ===\n", failures == 0 ? "GEÇTİ" : "BAŞARISIZ", failures);
    return failures == 0 ? 0 : 1;
}

} // namespace rotaist::gui
