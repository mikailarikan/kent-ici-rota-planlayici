// ============================================================================
// RotaİST — tests/test_service.cpp
// Faz 4: undo/redo, kapatma uyarıları, toplu sorgu kuyruğu, dışa aktarım.
// ============================================================================
#define DOCTEST_CONFIG_IMPLEMENT_WITH_MAIN
#include "doctest.h"
#include "io/loader.hpp"
#include "service/planner.hpp"
#include "service/editor.hpp"
#include "service/batch.hpp"
#include <fstream>
#include <filesystem>

using namespace rotaist;
static Network demo() { return io::load_network("data"); }
static int S(const Network& n, const char* name) { return n.stop_index_by_name(name); }

TEST_CASE("Undo/redo: kapat → rota değişir → undo → birebir eski durum") {
    Network net = demo();
    RoutePlanner pl(net);
    NetworkEditor ed(net);
    Route before = pl.plan(S(net,"Levent"), S(net,"Kadıköy"), QueryMode::Fast);
    REQUIRE(before.total_min == doctest::Approx(38.0));

    ed.close_segment("B1", "Sirkeci", "Üsküdar");
    Route closed = pl.plan(S(net,"Levent"), S(net,"Kadıköy"), QueryMode::Fast);
    CHECK(closed.total_min == doctest::Approx(38.0));   // 34 zaten en hızlı; tünel kapanınca Marmaray alternatifi gider
    CHECK(ed.can_undo());

    // Marmaray'ı tamamen etkisiz kılmak için 34 köprüsünü de kapatalım:
    ed.close_segment("34", "Gayrettepe", "Altunizade");
    Route both = pl.plan(S(net,"Levent"), S(net,"Kadıköy"), QueryMode::Fast);
    CHECK(both.total_min > 38.0);                        // artık vapur/Marmaray dolanacı

    REQUIRE(ed.undo());                                  // 34 köprüsü geri açıldı
    Route after_undo = pl.plan(S(net,"Levent"), S(net,"Kadıköy"), QueryMode::Fast);
    CHECK(after_undo.total_min == doctest::Approx(38.0));
    REQUIRE(ed.can_redo());
    REQUIRE(ed.redo());                                  // tekrar kapandı
    Route after_redo = pl.plan(S(net,"Levent"), S(net,"Kadıköy"), QueryMode::Fast);
    CHECK(after_redo.total_min == doctest::Approx(both.total_min));
    REQUIRE(ed.undo());
    REQUIRE(ed.undo());                                  // tünel de geri açıldı
    Route restored = pl.plan(S(net,"Levent"), S(net,"Kadıköy"), QueryMode::Fast);
    CHECK(restored.total_min == doctest::Approx(before.total_min));
    CHECK_FALSE(ed.can_undo());
}

TEST_CASE("Yeni düzenleme redo geçmişini siler") {
    Network net = demo();
    NetworkEditor ed(net);
    ed.close_segment("B1", "Sirkeci", "Üsküdar");
    ed.undo();
    CHECK(ed.can_redo());
    ed.close_segment("34", "Gayrettepe", "Altunizade");
    CHECK_FALSE(ed.can_redo());
    CHECK(ed.undo_depth() == 1);
}

TEST_CASE("Kapatma ağı bölerse Türkçe uyarı döner") {
    Network net = demo();
    NetworkEditor ed(net);
    std::string w = ed.close_segment("B1", "Bostancı", "Gebze");
    CHECK(w.find("UYARI") != std::string::npos);
    CHECK(net.component_count() == 2);
    ed.undo();
    CHECK(net.component_count() == 1);
}

TEST_CASE("Yoğunluk override undo/redo") {
    Network net = demo();
    NetworkEditor ed(net);
    net.set_hour(8 * 60);
    int lb = net.line_index("34");
    int ride = net.find_ride(lb, S(net,"Gayrettepe"), S(net,"Altunizade"));
    CHECK(net.congestion_of_ride(ride) == 2);
    ed.set_line_congestion("34", 0);
    CHECK(net.congestion_of_ride(ride) == 0);
    ed.undo();
    CHECK(net.congestion_of_ride(ride) == 2);
    ed.redo();
    CHECK(net.congestion_of_ride(ride) == 0);
    ed.set_segment_congestion("34", "Gayrettepe", "Altunizade", 3);
    CHECK(net.congestion_of_ride(ride) == 3);
    ed.undo();
    CHECK(net.congestion_of_ride(ride) == 0);
}

TEST_CASE("Hatalı düzenleme istisna fırlatır, durum bozulmaz") {
    Network net = demo();
    NetworkEditor ed(net);
    CHECK_THROWS_WITH(ed.close_segment("YOK", "A", "B"), doctest::Contains("Bilinmeyen hat"));
    CHECK_THROWS_WITH(ed.close_segment("M2", "Levent", "Kadıköy"), doctest::Contains("komşu segment"));
    CHECK_THROWS_WITH(ed.set_line_congestion("34", 9), doctest::Contains("kademesi"));
    CHECK(ed.undo_depth() == 0);
}

TEST_CASE("Toplu sorgu: FIFO kuyruk + results.json + sıralı özet") {
    Network net = demo();
    auto reqs = io::load_requests("data/requests.json");
    BatchProcessor bp(net);
    auto results = bp.run(reqs);
    REQUIRE(results.size() == 4);
    CHECK(results[0].route.status == RouteStatus::Ok);
    CHECK(results[0].route.total_min == doctest::Approx(38.0));  // Levent→Kadıköy statik
    CHECK(results[1].route.timed);                                // 08:00 hareket
    CHECK(results[2].route.transfers == 1);                       // Bağcılar→Gebze az aktarma
    // sıralı özet
    auto sorted = BatchProcessor::sorted_by_time(results);
    for (std::size_t i = 1; i < sorted.size(); ++i)
        CHECK(sorted[i].route.total_min >= sorted[i-1].route.total_min);
    // dışa aktarım
    ds::DynamicArray<RouteRequest> rs;
    ds::DynamicArray<Route> rr;
    for (auto& res : results) { rs.push_back(res.req); rr.push_back(res.route); }
    io::write_routes_json("build/test_results.json", net, rs, rr);
    std::ifstream f("build/test_results.json");
    REQUIRE(f.good());
    std::string content((std::istreambuf_iterator<char>(f)), std::istreambuf_iterator<char>());
    CHECK(content.find("\"status\": \"OK\"") != std::string::npos);
    CHECK(content.find("\"transfers\"") != std::string::npos);
    io::write_route_csv("build/test_route.csv", net, results[0].route);
    std::ifstream c("build/test_route.csv");
    REQUIRE(c.good());
}

TEST_CASE("Kapalı segment listesi sıralı ve doğru") {
    Network net = demo();
    NetworkEditor ed(net);
    ed.close_segment("34", "Şirinevler", "Zeytinburnu");
    ed.close_segment("B1", "Sirkeci", "Üsküdar");
    auto list = ed.closed_segments();
    REQUIRE(list.size() == 2);
    CHECK(list[0] < list[1]);   // quicksort sıralı
    CHECK(list[0].find("34") == 0);
}
