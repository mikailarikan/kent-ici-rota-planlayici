// ============================================================================
// RotaİST — tests/test_algo.cpp
// Faz 3: algoritma testleri — altın sorgular (elle hesap) + Bellman-Ford
// oraklesi + BFS/leksikografik çapraz doğrulaması + kenar durumlar.
// ============================================================================
#define DOCTEST_CONFIG_IMPLEMENT_WITH_MAIN
#include "doctest.h"
#include "io/loader.hpp"
#include "service/planner.hpp"
#include <random>
#include <vector>
#include <algorithm>

using namespace rotaist;

static Network demo() { return io::load_network("data"); }
static int S(const Network& n, const char* name) { return n.stop_index_by_name(name); }

// Bağımsız orak: Bellman-Ford (durum grafı, statik süre, cezasız).
static double bf_oracle(const Network& net, int from, int to) {
    std::size_t n = net.states.size();
    std::vector<double> dist(n, 1e18);
    for (int s : net.stop_states[from]) dist[s] = 0;
    for (std::size_t it = 0; it < n; ++it) {
        bool changed = false;
        for (std::size_t u = 0; u < n; ++u) {
            if (dist[u] >= 1e17) continue;
            for (const SEdge& e : net.adj[u]) {
                double w;
                if (e.transfer) w = e.walk;
                else {
                    if (net.rides[e.ride].closed) continue;
                    w = net.eff_time(e.ride);
                }
                if (dist[u] + w < dist[e.to] - 1e-9) { dist[e.to] = dist[u] + w; changed = true; }
            }
        }
        if (!changed) break;
    }
    double best = 1e18;
    for (int s : net.stop_states[to]) best = std::min(best, dist[s]);
    return best;
}

// ------------------------------------------------------------- altın sorgular
TEST_CASE("Altın: Levent→Kadıköy hızlı/statik = 38 dk, 3 aktarma (34 koridoru)") {
    Network net = demo();
    RoutePlanner pl(net);
    Route r = pl.plan(S(net,"Levent"), S(net,"Kadıköy"), QueryMode::Fast);
    REQUIRE(r.status == RouteStatus::Ok);
    CHECK(r.total_min == doctest::Approx(38.0));
    CHECK(r.transfers == 3);
    CHECK(r.ride_min == doctest::Approx(23.0));   // 2+15+3+3
    CHECK(r.walk_min == doctest::Approx(15.0));
}

TEST_CASE("Altın: aynı sorgu 08:00 yoğunluk profiliyle = 40 dk, 2 aktarma (Marmaray)") {
    Network net = demo();
    net.set_hour(8 * 60);
    RoutePlanner pl(net);
    Route r = pl.plan(S(net,"Levent"), S(net,"Kadıköy"), QueryMode::Fast);
    REQUIRE(r.status == RouteStatus::Ok);
    CHECK(r.total_min == doctest::Approx(40.0));
    CHECK(r.transfers == 2);
    // 34 koridoru artık 48.5 dk'ya çıktı → kazanan değişti (sunum anı)
    CHECK(r.congestion_score == doctest::Approx(0.0));  // tamamen raylı
}

TEST_CASE("Altın: seferli mod 08:00 hareket = 51 dk (beklemeler dahil)") {
    Network net = demo();
    net.set_hour(8 * 60);
    RoutePlanner pl(net);
    Route r = pl.plan(S(net,"Levent"), S(net,"Kadıköy"), QueryMode::Fast, 8 * 60);
    REQUIRE(r.status == RouteStatus::Ok);
    CHECK(r.timed);
    CHECK(r.transfers == 2);
    CHECK(r.wait_min == doctest::Approx(11.0));   // 0 + 9 + 2
    CHECK(r.total_min == doctest::Approx(51.0));  // 30 sürüş + 10 yürüme + 11 bekleme
}

TEST_CASE("Altın: Levent→Kadıköy az aktarma = 2 aktarma, 40 dk") {
    Network net = demo();
    RoutePlanner pl(net);
    Route r = pl.plan(S(net,"Levent"), S(net,"Kadıköy"), QueryMode::FewestTransfers);
    REQUIRE(r.status == RouteStatus::Ok);
    CHECK(r.transfers == 2);
    CHECK(r.total_min == doctest::Approx(40.0));
    TransferPlan tp = pl.transfer_plan(S(net,"Levent"), S(net,"Kadıköy"));
    CHECK(tp.found);
    CHECK(tp.transfers == 2);                     // BFS bağımsız doğrulama
}

TEST_CASE("Altın: Levent→Kadıköy az durak = 6 durak (34 zinciri)") {
    Network net = demo();
    RoutePlanner pl(net);
    Route r = pl.plan(S(net,"Levent"), S(net,"Kadıköy"), QueryMode::FewestStops);
    REQUIRE(r.status == RouteStatus::Ok);
    CHECK(r.stop_count == 6);
    CHECK(r.hops == 5);
}

TEST_CASE("Altın: Hacıosman→Sabiha Gökçen hızlı/statik = 57 dk, 3 aktarma") {
    Network net = demo();
    RoutePlanner pl(net);
    Route r = pl.plan(S(net,"Hacıosman"), S(net,"Sabiha Gökçen Havalimanı"), QueryMode::Fast);
    REQUIRE(r.status == RouteStatus::Ok);
    CHECK(r.total_min == doctest::Approx(57.0));
    CHECK(r.transfers == 3);
}

TEST_CASE("Altın: Taksim→Üsküdar hızlı/statik = 21 dk, 1 aktarma") {
    Network net = demo();
    RoutePlanner pl(net);
    Route r = pl.plan(S(net,"Taksim"), S(net,"Üsküdar"), QueryMode::Fast);
    REQUIRE(r.status == RouteStatus::Ok);
    CHECK(r.total_min == doctest::Approx(21.0));
    CHECK(r.transfers == 1);
}

TEST_CASE("Altın: Bağcılar→Gebze az aktarma = 1 aktarma (T1+B1)") {
    Network net = demo();
    RoutePlanner pl(net);
    Route r = pl.plan(S(net,"Bağcılar"), S(net,"Gebze"), QueryMode::FewestTransfers);
    REQUIRE(r.status == RouteStatus::Ok);
    CHECK(r.transfers == 1);
    CHECK(r.total_min == doctest::Approx(52.0));  // 21 + 5 + 26
}

TEST_CASE("Kenar durum: kaynak = hedef → 0 dk, 0 aktarma") {
    Network net = demo();
    RoutePlanner pl(net);
    Route r = pl.plan(S(net,"Yenikapı"), S(net,"Yenikapı"), QueryMode::Fast);
    REQUIRE(r.status == RouteStatus::Ok);
    CHECK(r.total_min == 0);
    CHECK(r.transfers == 0);
    CHECK(r.stop_count == 1);
}

TEST_CASE("Kenar durum: bilinmeyen durak → UNKNOWN_STOP") {
    Network net = demo();
    RoutePlanner pl(net);
    Route r = pl.plan("YokBöyleDurak", "Kadıköy", QueryMode::Fast);
    CHECK(r.status == RouteStatus::UnknownStop);
}

TEST_CASE("Kenar durum: Gebze izole edilirse → NO_PATH") {
    Network net = demo();
    int b1 = net.line_index("B1");
    int r = net.find_ride(b1, S(net,"Bostancı"), S(net,"Gebze"));
    net.set_ride_closed(r, true);
    RoutePlanner pl(net);
    Route route = pl.plan(S(net,"Levent"), S(net,"Gebze"), QueryMode::Fast);
    CHECK(route.status == RouteStatus::NoPath);
    CHECK(net.component_count() == 2);
}

TEST_CASE("Kapatma: Marmaray tüneli kapanınca rota 34 köprüsüne kayar") {
    Network net = demo();
    int b1 = net.line_index("B1");
    int tunnel = net.find_ride(b1, S(net,"Sirkeci"), S(net,"Üsküdar"));
    net.set_ride_closed(tunnel, true);
    RoutePlanner pl(net);
    Route r = pl.plan(S(net,"Levent"), S(net,"Kadıköy"), QueryMode::Fast);
    REQUIRE(r.status == RouteStatus::Ok);
    CHECK(r.total_min == doctest::Approx(38.0));  // 34 koridoru
    CHECK(r.transfers == 3);
    bool uses34 = false;
    for (int ride : r.ride_edges) if (net.rides[ride].line == net.line_index("34")) uses34 = true;
    CHECK(uses34);
}

// ------------------------------------------------------- orak çapraz doğrulama
TEST_CASE("Dijkstra ↔ Bellman-Ford: 40 rastgele sorgu + kapatmalı senaryolar") {
    Network net = demo();
    RoutePlanner pl(net);
    std::mt19937 rng(2026);
    for (int trial = 0; trial < 40; ++trial) {
        int a = rng() % net.stops.size(), b = rng() % net.stops.size();
        if (trial % 5 == 4) {   // bazı turlarda rastgele segment kapat
            int r = rng() % net.rides.size();
            net.set_ride_closed(r, true);
        }
        Route r = pl.plan(a, b, QueryMode::Fast);
        double oracle = bf_oracle(net, a, b);
        if (oracle >= 1e17) {
            CHECK(r.status == RouteStatus::NoPath);
        } else {
            REQUIRE(r.status == RouteStatus::Ok);
            CHECK(r.total_min == doctest::Approx(oracle).epsilon(1e-6));
        }
        if (trial % 5 == 4) {   // kapatmayı geri aç
            for (auto& re : net.rides) re.closed = false;
        }
    }
}

TEST_CASE("BFS aktarma sayısı ↔ leksikografik Dijkstra: 30 rastgele sorgu") {
    Network net = demo();
    RoutePlanner pl(net);
    std::mt19937 rng(77);
    for (int trial = 0; trial < 30; ++trial) {
        int a = rng() % net.stops.size(), b = rng() % net.stops.size();
        if (a == b) continue;
        TransferPlan tp = pl.transfer_plan(a, b);
        Route r = pl.plan(a, b, QueryMode::FewestTransfers);
        REQUIRE(tp.found);
        REQUIRE(r.status == RouteStatus::Ok);
        CHECK(r.transfers == tp.transfers);
    }
}

TEST_CASE("Alternatifler: farklı, sıralı, ilki en iyi") {
    Network net = demo();
    RoutePlanner pl(net);
    auto alts = pl.with_alternatives(S(net,"Levent"), S(net,"Kadıköy"), QueryMode::Fast, -1, 3);
    REQUIRE(alts.size() >= 2);
    CHECK(alts[0].total_min == doctest::Approx(38.0));
    for (std::size_t i = 1; i < alts.size(); ++i)
        CHECK(alts[i].total_min >= alts[i-1].total_min);
    // imzalar farklı olmalı
    for (std::size_t i = 0; i < alts.size(); ++i)
        for (std::size_t j = i + 1; j < alts.size(); ++j) {
            bool same = alts[i].state_path.size() == alts[j].state_path.size();
            if (same)
                for (std::size_t k = 0; k < alts[i].state_path.size(); ++k)
                    if (alts[i].state_path[k] != alts[j].state_path[k]) { same = false; break; }
            CHECK_FALSE(same);
        }
}

TEST_CASE("Çok kriterli: konfor modu aktarmadan kaçar") {
    Network net = demo();
    RoutePlanner pl(net);
    Route fast = pl.plan(S(net,"Levent"), S(net,"Kadıköy"), QueryMode::Fast);
    Route comfort = pl.plan(S(net,"Levent"), S(net,"Kadıköy"), QueryMode::Comfort);
    REQUIRE(comfort.status == RouteStatus::Ok);
    CHECK(comfort.transfers <= fast.transfers);   // 2 <= 3
    CHECK(comfort.transfers == 2);
}
