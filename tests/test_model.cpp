// ============================================================================
// RotaİST — tests/test_model.cpp
// Faz 2: veri modeli + I/O + doğrulama testleri.
// ============================================================================
#define DOCTEST_CONFIG_IMPLEMENT_WITH_MAIN
#include "doctest.h"
#include "io/loader.hpp"
#include <fstream>
#include <filesystem>

using namespace rotaist;

static Network demo() { return io::load_network("data"); }

TEST_CASE("Demo veri seti yüklenir ve graf istatistikleri doğru") {
    Network net = demo();
    REQUIRE(net.stops.size() == 46);
    REQUIRE(net.lines.size() == 9);
    REQUIRE(net.state_count() == 66);          // Σ hat durakları
    REQUIRE(net.ride_count() == 57);           // Σ segment
    REQUIRE(net.transfer_edge_count() == 48);  // Σ k(k-1)
    std::size_t edges = 0;
    for (const auto& l : net.adj) edges += l.size();
    REQUIRE(edges == 162);                     // 114 sürüş + 48 aktarma
    REQUIRE(net.component_count() == 1);
    int transfer_stops = 0;
    for (const auto& sl : net.stop_lines) if (sl.size() > 1) ++transfer_stops;
    REQUIRE(transfer_stops == 16);
}

TEST_CASE("İndeksler: id (binary search), ad (hash), AVL, Trie") {
    Network net = demo();
    int lev = net.stop_index_by_id(4);
    REQUIRE(lev >= 0);
    REQUIRE(net.stops[lev].name == "Levent");
    REQUIRE(net.stop_index_by_name("Levent") == lev);
    REQUIRE(net.stop_index_by_name("LEVENT") == lev);       // katlama
    REQUIRE(net.stop_index_by_name("İTÜ Ayazağa") == net.stop_index_by_id(3));
    REQUIRE(net.resolve_stop("4") == lev);
    REQUIRE(net.resolve_stop("Kadıköy") == net.stop_index_by_id(33));
    REQUIRE(net.stop_index_by_id(999) == -1);
    REQUIRE(net.line_index("M2") == 0);
    REQUIRE(net.line_index("34") >= 0);
    REQUIRE(net.line_index("YOK") == -1);

    // AVL alfabetik gezinme sıralı olmalı
    std::string prev;
    bool sorted = true;
    net.name_avl.in_order([&](const std::string& k, const int&) {
        if (!prev.empty() && k < prev) sorted = false;
        prev = k;
    });
    REQUIRE(sorted);
    REQUIRE(net.name_avl.size() == 46);
    REQUIRE(net.name_avl.verify());

    // Trie önerileri
    auto sug = net.name_trie.suggestions("mec", 5);
    REQUIRE(sug.size() >= 1);
    REQUIRE(net.stops[sug[0].value].name == "Mecidiyeköy");
}

TEST_CASE("Prefix-sum: hat içi süre O(1) — Levent→Yenikapı M2 = 16 dk") {
    Network net = demo();
    int m2 = net.line_index("M2");
    const Line& ln = net.lines[m2];
    int pa = -1, pb = -1;
    for (std::size_t p = 0; p < ln.stop_ids.size(); ++p) {
        if (ln.stop_ids[p] == 4) pa = (int)p;    // Levent
        if (ln.stop_ids[p] == 11) pb = (int)p;   // Yenikapı
    }
    REQUIRE(net.ride_time_between(m2, pa, pb) == 16.0);
    REQUIRE(net.ride_time_between(m2, pb, pa) == 16.0);   // ters yön
}

TEST_CASE("Sefer dizisi + binary search: 08:15 sonrası ilk M2 = 08:18") {
    Network net = demo();
    int m2 = net.line_index("M2");
    REQUIRE(net.next_departure(m2, 8 * 60 + 15) == 8 * 60 + 18);
    REQUIRE(net.next_departure(m2, 6 * 60) == 6 * 60);        // tam eşleşme
    REQUIRE(net.next_departure(m2, 23 * 60 + 59) == 24 * 60); // son sefer
    REQUIRE(net.next_departure(m2, 24 * 60 + 1) == 6 * 60 + 1440); // ertesi gün
    int v1 = net.line_index("V1");
    REQUIRE(net.next_departure(v1, 7 * 60) == 7 * 60);        // vapur 07:00 başlar
}

TEST_CASE("Yoğunluk: saat profili + override zinciri") {
    Network net = demo();
    int lb = net.line_index("34");
    int ride = net.find_ride(lb, net.stop_index_by_name("Gayrettepe"), net.stop_index_by_name("Altunizade"));
    REQUIRE(ride >= 0);
    REQUIRE(net.congestion_of_ride(ride) == 0);               // statik
    net.set_hour(8 * 60);
    REQUIRE(net.congestion_of_ride(ride) == 2);               // rush profili
    REQUIRE(net.eff_time(ride) == doctest::Approx(8.0 * 1.7)); // 1 + 0.35*2
    net.set_line_congestion(lb, 3);
    REQUIRE(net.congestion_of_ride(ride) == 3);               // hat override
    net.set_ride_congestion(ride, 1);
    REQUIRE(net.congestion_of_ride(ride) == 1);               // segment override en güçlü
    int m2 = net.line_index("M2");
    int r2 = net.find_ride(m2, net.stop_index_by_name("Levent"), net.stop_index_by_name("Gayrettepe"));
    REQUIRE(net.congestion_of_ride(r2) == 0);                 // raylı: default profil 0
}

TEST_CASE("find_ride ve kapatma bayrağı") {
    Network net = demo();
    int b1 = net.line_index("B1");
    int r = net.find_ride(b1, net.stop_index_by_name("Sirkeci"), net.stop_index_by_name("Üsküdar"));
    REQUIRE(r >= 0);
    REQUIRE(net.find_ride(b1, net.stop_index_by_name("Üsküdar"), net.stop_index_by_name("Sirkeci")) == r);
    REQUIRE_FALSE(net.rides[r].closed);
    net.set_ride_closed(r, true);
    REQUIRE(net.rides[r].closed);
    REQUIRE(net.component_count() == 1);   // alternatif köprü/vapur var, ağ kopmaz
    net.set_ride_closed(r, false);
}

// ------------------------------------------------------- doğrulama hataları
namespace fs = std::filesystem;
static void write_minimal(const std::string& dir, const std::string& lines_json,
                          const std::string& stops_csv = "id,name,district,x,y\n1,A,X,0,0\n2,B,Y,1,1\n") {
    fs::create_directories(dir);
    std::ofstream(dir + "/stops.csv") << stops_csv;
    std::ofstream(dir + "/lines.json") << lines_json;
    std::ofstream(dir + "/config.json") << "{}";
}
static const char* kGoodLine = R"({"lines":[{"id":"L1","name":"L1","mode":"metro","color":"#112233",
 "headway_min":5,"service":{"start":"06:00","end":"24:00"},"congestion_sensitivity":0,
 "stops":[1,2],"segment_times":[3]}]})";

TEST_CASE("Doğrulama: bozuk dosyalar Türkçe hatayla reddedilir") {
    std::string dir = "build/tmp_validate";
    write_minimal(dir, kGoodLine);
    REQUIRE_NOTHROW(io::load_network(dir));

    write_minimal(dir, R"({"lines":[{"id":"L1","name":"L1","mode":"metro","headway_min":5,
      "service":{"start":"06:00","end":"24:00"},"stops":[1,2],"segment_times":[-3]}]})");
    CHECK_THROWS_WITH(io::load_network(dir), doctest::Contains("segment süreleri"));

    write_minimal(dir, R"({"lines":[{"id":"L1","name":"L1","mode":"metro","headway_min":5,
      "service":{"start":"06:00","end":"24:00"},"stops":[1,99],"segment_times":[3]}]})");
    CHECK_THROWS_WITH(io::load_network(dir), doctest::Contains("bilinmeyen durak"));

    write_minimal(dir, R"({"lines":[{"id":"L1","name":"L1","mode":"metro","headway_min":5,
      "service":{"start":"06:00","end":"24:00"},"stops":[1,2],"segment_times":[3,4]}]})");
    CHECK_THROWS_WITH(io::load_network(dir), doctest::Contains("eleman olmalı"));

    write_minimal(dir, kGoodLine, "id,name,district,x,y\n1,A,X,0,0\n1,B,Y,1,1\n");
    CHECK_THROWS_WITH(io::load_network(dir), doctest::Contains("yinelenen durak id"));

    write_minimal(dir, R"({"lines":[{"id":"L1","name":"L1","mode":"metro","headway_min":0,
      "service":{"start":"06:00","end":"24:00"},"stops":[1,2],"segment_times":[3]}]})");
    CHECK_THROWS_WITH(io::load_network(dir), doctest::Contains("headway_min pozitif"));

    CHECK_THROWS_WITH(io::load_network("build/yok_klasor"), doctest::Contains("Dosya açılamadı"));
    fs::remove_all(dir);
}

TEST_CASE("requests.json yüklenir") {
    auto reqs = io::load_requests("data/requests.json");
    REQUIRE(reqs.size() == 4);
    REQUIRE(reqs[0].from == "Levent");
    REQUIRE(reqs[0].to == "Kadıköy");
    REQUIRE(reqs[1].depart == "08:00");
}
