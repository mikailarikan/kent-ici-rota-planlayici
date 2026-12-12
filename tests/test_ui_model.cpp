// ============================================================================
// RotaİST — tests/test_ui_model.cpp
// Aşama 7 kullanıcı arayüzü modellerinin kalıcı testleri:
//   * ISO tarih doğrulama ve hafta günü,
//   * uzamsal durak katmanının görünür alan sorgusu ve en yakın durak,
//   * profil değişiminde seçim/rota/tarih temizliği,
//   * geometri ve aktarma doğrulama etiketlerinin abartısız olması.
// GUI penceresi açılmaz; saf modeller sınanır.
// ============================================================================
#define DOCTEST_CONFIG_IMPLEMENT_WITH_MAIN
#include "doctest.h"
#include "gui/state.hpp"
#include "gui/route_dates.hpp"
#include "gui/startup.hpp"
#include "gui/map/stop_layer.hpp"
#include "app/route_api.hpp"
#include "app/full_provider.hpp"
#include "transit/network.hpp"

#include <memory>
#include <string>
#include <vector>

using namespace rotaist;

TEST_CASE("ISO tarih doğrulama ve hafta günü") {
    using gui::valid_iso_date;
    using gui::iso_weekday;

    CHECK(valid_iso_date("2026-12-08"));
    CHECK(valid_iso_date("2024-02-29"));      // artık yıl
    CHECK_FALSE(valid_iso_date("2023-02-29"));
    CHECK_FALSE(valid_iso_date("2026-13-01"));
    CHECK_FALSE(valid_iso_date("2026-00-10"));
    CHECK_FALSE(valid_iso_date("2026-04-31"));
    CHECK_FALSE(valid_iso_date("08.12.2026"));
    CHECK_FALSE(valid_iso_date("2026-12-8"));
    CHECK_FALSE(valid_iso_date(""));
    CHECK(valid_iso_date("1900-01-01"));

    CHECK(iso_weekday("2026-12-08") == 1);    // Salı
    CHECK(iso_weekday("2026-12-07") == 0);    // Pazartesi
    CHECK(iso_weekday("2026-12-13") == 6);    // Pazar
    CHECK(iso_weekday("bad") == -1);
    CHECK(std::string(gui::weekday_label(1)) == "Salı");
}

TEST_CASE("Uzamsal durak katmanı görünür alanı ve en yakını doğru seçer") {
    std::vector<gui::StopMarker> markers;
    for (int i = 0; i < 100; ++i) {
        gui::StopMarker m;
        m.place = 1000 + i;
        m.world = {(i % 10) * 0.001, (i / 10) * 0.001};
        markers.push_back(m);
    }
    gui::StopLayer layer;
    layer.build(markers);
    CHECK(layer.size() == 100);
    CHECK(layer.find_place(1005) >= 0);
    CHECK(layer.find_place(99999) == -1);

    std::vector<int> hits;
    layer.query({-0.0001, -0.0001}, {0.0011, 0.0011}, hits);
    CHECK(hits.size() == 4);                  // 2x2 hücre köşesi
    for (int i : hits) CHECK(layer.markers()[i].world.x <= 0.0011);

    // Geniş sorgu doğrusal taramaya düşer ve tümünü bulur.
    layer.query({0.0, 0.0}, {1.0, 1.0}, hits);
    CHECK(hits.size() == 100);

    // En yakın: (0.0021, 0.0021) noktasına en yakın marker.
    const int nearest_idx = layer.nearest({0.0021, 0.0021}, 0.01);
    REQUIRE(nearest_idx >= 0);
    CHECK(layer.markers()[nearest_idx].place == 1022);
    CHECK(layer.nearest({0.5, 0.5}, 0.001) == -1);   // yarıçap dışında
}

TEST_CASE("Varsayılan açılış Tüm İstanbul, yoksa Gerçek MVP, yoksa Demo") {
    CHECK(gui::choose_initial_profile(true, true, true) == app::Profile::Full);
    CHECK(gui::choose_initial_profile(true, false, false) == app::Profile::Full);
    CHECK(gui::choose_initial_profile(false, true, true) == app::Profile::Real);
    CHECK(gui::choose_initial_profile(false, false, true) == app::Profile::Demo);
}

TEST_CASE("Profil değişimi seçim, arama metni, rota ve tarih durumunu temizler") {
    gui::GuiState st;
    st.profile = app::Profile::Full;
    st.use_datetime = true;
    st.depart_min = 510;
    st.select_origin(12, "Esenler");
    st.select_dest(34, "Göztepe");
    st.routes.push_back(app::RouteResult{});
    st.routes.back().found = true;
    st.has_result = true;
    st.select_leg(2);
    st.leg_focus_scroll = true;

    st.switch_profile(app::Profile::Real);
    CHECK(st.profile == app::Profile::Real);
    CHECK(st.origin == -1);
    CHECK(st.dest == -1);
    CHECK(st.from_text.empty());
    CHECK(st.to_text.empty());
    CHECK(st.routes.empty());
    CHECK_FALSE(st.has_result);
    CHECK(st.selected_leg == -1);
    CHECK_FALSE(st.use_datetime);
    CHECK_FALSE(st.leg_focus_scroll);

    // Aynı profile geçiş hiçbir şeyi değiştirmez.
    st.select_origin(5, "X");
    st.switch_profile(app::Profile::Real);
    CHECK(st.origin == 5);

    // Seçim metni değişince indeks geçersizleşir ve sonuç bayatlar.
    st.has_result = true;
    st.edit_origin_text("yeni");
    CHECK(st.origin == -1);
    CHECK(st.result_stale);
}

TEST_CASE("Geometri ve aktarma etiketleri abartısız") {
    using app::LegGeometry;
    CHECK(std::string(app::leg_geometry_label(LegGeometry::Official)).find("bağımsız doğrulanmadı") !=
          std::string::npos);
    CHECK(std::string(app::leg_geometry_label(LegGeometry::StopPolyline)).find("ray/yol değil") !=
          std::string::npos);
    CHECK(std::string(app::leg_geometry_label(LegGeometry::Schematic)).find("gerçek güzergâh değil") !=
          std::string::npos);
    CHECK(std::string(app::leg_geometry_label(LegGeometry::Gtfs2024)).find("tarihî") !=
          std::string::npos);
    for (LegGeometry g : {LegGeometry::Official, LegGeometry::Gtfs2024,
                          LegGeometry::StopPolyline, LegGeometry::Schematic, LegGeometry::None}) {
        CHECK(std::string(app::leg_geometry_label(g)).find("doğrulanmış") == std::string::npos);
    }

    // Aktarma sınıfları hiçbir zaman bağımsız doğrulanmış demez.
    for (auto v : {transit::TransferVerification::SourceListed,
                   transit::TransferVerification::CuratedUnverified}) {
        const std::string label = transit::transfer_verification_label(v);
        CHECK(label.find("bağımsız doğrulanmadı") != std::string::npos);
        CHECK(label.find("doğrulanmış") == std::string::npos);
    }

    app::RouteLeg leg;
    CHECK(leg.geometry == LegGeometry::Unknown);
    CHECK_FALSE(leg.walk_distance_known);
    app::RouteResult r;
    CHECK(app::route_count_summary(r) == "Rota yok");
}

TEST_CASE("Full rota: sürüş geometrisi ve aktarma kaynağı ayrı raporlanır") {
    static std::unique_ptr<transit::Network> net;
    static std::string error;
    if (!net)
        net = std::make_unique<transit::Network>(
            transit::Network::load("data/network/network.json", &error));
    REQUIRE(net->ready());
    app::FullRouteProvider provider(*net, "test");

    const int from = net->find_stop("METRO:M-M1B-S-H-I-05");
    const int to = net->find_stop("METRO:M-M04-S-H-I-05");
    REQUIRE(from >= 0);
    REQUIRE(to >= 0);
    app::RouteOptions opt;
    opt.mode = QueryMode::Fast;
    opt.alternatives = 3;
    const auto routes = provider.routes(from, to, opt);
    REQUIRE(!routes.empty());
    REQUIRE(routes[0].found);

    bool saw_ride = false, saw_transfer = false;
    for (const auto& leg : routes[0].legs) {
        CHECK(leg.note.find("Doğrulanmış aktarma") == std::string::npos);
        if (leg.transfer) {
            saw_transfer = true;
            CHECK(leg.geometry == app::LegGeometry::None);
            if (leg.walk_distance_known) {
                CHECK(leg.walk_m >= 0);
                CHECK(leg.walk_verification.find("bağımsız doğrulanmadı") != std::string::npos);
                CHECK(!leg.walk_source.empty());
            }
        } else if (leg.ride_segments > 0) {
            saw_ride = true;
            CHECK(leg.geometry != app::LegGeometry::Unknown);
            CHECK(leg.note.find("Geometri:") != std::string::npos);
        }
    }
    CHECK(saw_ride);
    CHECK(saw_transfer);
}

TEST_CASE("konum uçları, yerel tarih ve eski sonuç temizliği") {
    gui::GuiState st;
    // Sabit "2026-12-08" yerine bilgisayarın yerel tarihi kullanılır.
    const std::string today = gui::local_today_iso();
    CHECK(std::string(st.service_date) == today);
    CHECK(gui::valid_iso_date(st.service_date));

    st.profile = app::Profile::Full;
    st.select_origin_point(41.046867, 28.897144, "Forum İstanbul", "Bayrampaşa");
    st.select_dest_point(41.043000, 29.009000, "Yıldız Teknik");
    CHECK(st.origin_ready());
    CHECK(st.dest_ready());
    CHECK(st.origin_has_point);
    CHECK(st.dest_has_point);
    CHECK(!st.origin_district.empty());
    CHECK(st.can_compute());

    // Aynı konum reddedilir; gerçek durak indeksleri karışmaz.
    st.select_dest_point(41.046867, 28.897144, "Aynı yer");
    CHECK(!st.can_compute());
    CHECK(st.compute_blocker().find("aynı") != std::string::npos);

    // Başlangıç/varış değiştirme konum uçlarını da taşır.
    st.select_dest_point(41.050000, 29.010000, "Başka yer");
    st.swap_selection();
    CHECK(st.origin_has_point);
    CHECK(st.from_text == "Başka yer");
    CHECK(st.origin_label == "Başka yer");

    // Metin düzenlenince konum ucu geçersiz olur (bayat seçim kalmaz).
    st.edit_origin_text("kad");
    CHECK(!st.origin_has_point);
    CHECK(!st.origin_ready());

    // Sonuç varken seçim değişirse sonuç "güncel değil" işaretlenir; eski
    // sonucu güncel gibi göstermemek için clear_result ile tamamen silinir.
    app::RouteResult dummy;
    dummy.found = true;
    st.routes.push_back(dummy);
    st.has_result = true;
    st.mark_stale();
    CHECK(st.result_stale);
    CHECK(st.current() != nullptr);
    st.clear_result();
    CHECK(st.current() == nullptr);
    CHECK(st.routes.empty());
    CHECK(!st.has_result);

    // Profil değişimi konum uçlarını ve tarih durumunu sıfırlar.
    st.select_origin_point(41.0, 29.0, "A");
    st.select_dest_point(41.1, 29.1, "B");
    st.use_datetime = true;
    st.switch_profile(app::Profile::Real);
    CHECK(!st.origin_has_point);
    CHECK(!st.dest_has_point);
    CHECK(!st.use_datetime);
    CHECK(st.origin == -1);
    CHECK(st.dest == -1);
}

