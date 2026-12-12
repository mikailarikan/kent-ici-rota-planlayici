// ============================================================================
// RotaİST — tests/test_places.cpp
// Gerçek OSM yer/adres paketi (data/places/) üzerinde kalıcı testler:
//   * indeks yükleme ve durak ilçesi eşlemesi,
//   * Türkçe katlama, kelime öneki, bitişik yazım ve yazım hatası,
//   * kategori filtresi ve "Bunu mu demek istediniz?",
//   * durak aramasında hat kodu / tür / çok kelimeli sorgu,
//   * aynı adlı durakların gruplanması (graf birleştirmesi değil),
//   * konumdan konuma çok kaynaklı rota ve su geçişi koruması.
// Sentetik veri kullanılmaz; tüm aramalar gerçek İstanbul kayıtlarındadır.
// ============================================================================
#define DOCTEST_CONFIG_IMPLEMENT_WITH_MAIN
#include "doctest.h"

#include "app/full_provider.hpp"
#include "app/unified_search.hpp"
#include "places/place_index.hpp"

#include <chrono>
#include <cmath>
#include <cstdio>
#include <memory>
#include <string>

using namespace rotaist;

namespace {

places::PlaceIndex& index() {
    static places::PlaceIndex idx;
    static bool loaded = false;
    if (!loaded) {
        std::string err;
        loaded = idx.load("data/places/places.tsv", &err);
        idx.load_stop_districts("data/places/stop_districts.tsv", &err);
    }
    return idx;
}

const transit::Network& network() {
    static transit::Network net = transit::Network::load("data/network/network.json");
    return net;
}

const app::FullRouteProvider& provider() {
    static app::FullRouteProvider p(network(), "", &index());
    return p;
}

bool has_text(const std::string& hay, const std::string& needle) {
    return hay.find(needle) != std::string::npos;
}

bool any_title_has(const std::vector<places::PlaceHit>& hits, const std::string& needle) {
    for (const auto& h : hits)
        if (has_text(index().at(h.index).name, needle)) return true;
    return false;
}

} // namespace

TEST_CASE("OSM yer indeksi yüklenir ve durak ilçeleri eşlenir") {
    REQUIRE(index().ready());
    CHECK(index().size() > 100000);
    CHECK(index().count_kind(places::PlaceKind::Poi) > 50000);
    CHECK(index().count_kind(places::PlaceKind::Address) > 10000);
    CHECK(index().count_kind(places::PlaceKind::Street) > 10000);
    CHECK(index().stop_district_count() > 15000);
    // İlçe yalnız gerçek idari sınır eşleşmesinden gelir; boş olabilir.
    std::string district;
    for (int i = 0; i < static_cast<int>(network().stops.size()); ++i) {
        const std::string d = index().stop_district(network().stops[i].id);
        if (!d.empty()) { district = d; break; }
    }
    CHECK(!district.empty());
}

TEST_CASE("Yer/adres araması: tam ad, katlama, önek, bitişik yazım, yazım hatası") {
    using places::PlaceFilter;
    const auto forum = index().search("Forum İstanbul", PlaceFilter::All, 10);
    REQUIRE(!forum.empty());
    CHECK(has_text(index().at(forum.front().index).name, "Forum İstanbul"));

    const auto forum_typo = index().search("forum istanbl", PlaceFilter::All, 10);
    REQUIRE(!forum_typo.empty());
    CHECK(any_title_has(forum_typo, "Forum İstanbul"));

    const auto forum_short = index().search("forum ist", PlaceFilter::Places, 10);
    REQUIRE(!forum_short.empty());
    CHECK(any_title_has(forum_short, "Forum İstanbul"));

    const auto ytu = index().search("Yildz Teknik", PlaceFilter::All, 10);
    REQUIRE(!ytu.empty());
    CHECK(any_title_has(ytu, "Yıldız Teknik"));

    const auto joined = index().search("sancak tepe", PlaceFilter::Places, 10);
    REQUIRE(!joined.empty());
    CHECK(any_title_has(joined, "Sancaktepe"));

    const auto ascii_district = index().search("kadikoy", PlaceFilter::Places, 10);
    REQUIRE(!ascii_district.empty());
    CHECK(any_title_has(ascii_district, "Kadıköy"));

    const auto street = index().search("bagdat cad", PlaceFilter::Addresses, 10);
    REQUIRE(!street.empty());
    CHECK(any_title_has(street, "Bağdat"));

    const auto mall = index().search("istinye prk", PlaceFilter::All, 10);
    REQUIRE(!mall.empty());
    CHECK(any_title_has(mall, "İstinye"));

    const auto cevahir = index().search("cevahir avm", PlaceFilter::All, 10);
    REQUIRE(!cevahir.empty());
    CHECK(any_title_has(cevahir, "Cevahir"));
}

TEST_CASE("Kategori filtresi ve yazım önerisi") {
    using places::PlaceFilter;
    const auto addresses = index().search("bagdat", PlaceFilter::Addresses, 20);
    CHECK(!addresses.empty());
    for (const auto& h : addresses) {
        const auto k = index().at(h.index).kind;
        const bool ok_addr = k == places::PlaceKind::Address;
        const bool ok_street = k == places::PlaceKind::Street;
        CHECK((ok_addr || ok_street));
    }
    const auto stops_here = index().search("kadikoy", PlaceFilter::Stops, 5);
    CHECK(stops_here.empty());   // durak sonuçları sağlayıcıdan gelir
    const auto suggestion = index().suggest("forum istanbl");
    CHECK((suggestion.empty() || has_text(suggestion, "Forum")));
    // Bozuk/eksik paket çökmez; açık hata döner.
    places::PlaceIndex missing;
    std::string err;
    CHECK_FALSE(missing.load("data/places/yok.tsv", &err));
    CHECK(!err.empty());
}

TEST_CASE("Durak araması: çok kelime, hat kodu ve tür birlikte") {
    const auto& p = provider();
    REQUIRE(p.ready());

    const auto sancak_metro = p.search("Sancaktepe Metro", 10);
    REQUIRE(!sancak_metro.empty());
    CHECK(p.place(sancak_metro.front().place).mode == "metro");
    CHECK(has_text(p.place(sancak_metro.front().place).name, "Sancaktepe"));

    const auto m1 = p.search("M1", 20);
    REQUIRE(!m1.empty());
    bool m1_line = false;
    for (const auto& h : m1)
        for (const auto& code : p.place(h.place).lines)
            if (code == "M1A" || code == "M1B") m1_line = true;
    CHECK(m1_line);

    const auto t500 = p.search("500T", 10);
    REQUIRE(!t500.empty());
    bool line_500t = false;
    for (const auto& h : t500)
        for (const auto& code : p.place(h.place).lines)
            if (code == "500T") line_500t = true;
    CHECK(line_500t);

    const auto goztepe_m4 = p.search("Göztepe M4", 10);
    REQUIRE(!goztepe_m4.empty());
    CHECK(p.place(goztepe_m4.front().place).mode == "metro");

    const auto marmary = p.search("marmary", 10);
    REQUIRE(!marmary.empty());
    CHECK(p.place(marmary.front().place).mode == "marmaray");

    // "Sancaktepe" tek başına tüm kayıtları döndürür; ilk 10 ile sınırlı
    // olsa da metro durağı kaybolmaz (grup başlığı olarak).
    app::UnifiedSearch us(p, &index());
    const auto u = us.query("Sancaktepe", app::SearchCategory::All, 20);
    REQUIRE(!u.entries.empty());
    bool metro_group = false, bus_group = false;
    for (const auto& e : u.entries) {
        if (e.category == "Metro" && has_text(e.title, "Sancaktepe")) metro_group = true;
        if (e.category == "Otobüs" && e.group_count > 1) bus_group = true;
    }
    CHECK(metro_group);
    CHECK(bus_group);
}

TEST_CASE("Birleşik arama: yer ve durak ayrımı, kategori filtresi") {
    const auto& p = provider();
    app::UnifiedSearch us(p, &index());

    const auto forum = us.query("Forum İstanbul", app::SearchCategory::All, 12);
    REQUIRE(!forum.entries.empty());

    // AVM, aynı adlı otobüs durağının arkasında olsa da ilk sonuçlarda yer alır.
    bool forum_place = false;
    for (std::size_t i = 0; i < forum.entries.size() && i < 8; ++i) {
        if (forum.entries[i].kind == app::UnifiedEntry::Kind::Stop) continue;
        if (has_text(forum.entries[i].title, "Forum İstanbul") &&
            has_text(forum.entries[i].title, "Alışveriş"))
            forum_place = true;
    }
    CHECK(forum_place);

    const auto only_stops = us.query("Forum İstanbul", app::SearchCategory::Stops, 12);
    for (const auto& e : only_stops.entries)
        CHECK(e.kind == app::UnifiedEntry::Kind::Stop);

    const auto kadikoy = us.query("Kadıköy", app::SearchCategory::All, 20);
    REQUIRE(!kadikoy.entries.empty());
    bool district = false;
    bool stop_shown = false;
    for (const auto& e : kadikoy.entries) {
        if (e.kind == app::UnifiedEntry::Kind::District) district = true;
        if (e.kind == app::UnifiedEntry::Kind::Stop) stop_shown = true;
    }
    CHECK(district);
    CHECK(stop_shown);   // yerler durakları tamamen gizlemez

    // Aynı adlı duraklar grupta toplanır ama üyeler ayrı kalır.
    for (const auto& e : kadikoy.entries) {
        if (e.group_count > 1) {
            CHECK(e.members.size() >= 2);
            CHECK(e.members.size() == static_cast<std::size_t>(e.group_count));
        }
    }
}

TEST_CASE("Yakın durak adayları ve konumdan konuma rota") {
    const auto& net = network();
    const auto& p = provider();
    geo::GeoPoint forum{41.046867, 28.897144};   // Forum İstanbul (OSM)
    const auto nearby = net.nearby_stops(forum, 1200, 6);
    REQUIRE(!nearby.empty());
    CHECK(nearby.size() <= 6);
    for (std::size_t i = 1; i < nearby.size(); ++i)
        CHECK(nearby[i - 1].second <= nearby[i].second);
    CHECK(net.stop_routable(nearby.front().first));

    const auto ytu_hits = index().search("Yildz Teknik", places::PlaceFilter::Places, 5);
    REQUIRE(!ytu_hits.empty());
    const places::Place& ytu = index().at(ytu_hits.front().index);

    app::RouteEndpoint a;
    a.has_point = true;
    a.lat = forum.lat;
    a.lon = forum.lon;
    a.label = "Forum İstanbul";
    a.district = "Bayrampaşa";
    app::RouteEndpoint b;
    b.has_point = true;
    b.lat = ytu.lat;
    b.lon = ytu.lon;
    b.label = ytu.name;
    b.district = ytu.district;

    app::RouteOptions opt;
    opt.mode = QueryMode::Fast;
    opt.alternatives = 1;
    const auto routes = p.routes_endpoints(a, b, opt);
    REQUIRE(!routes.empty());
    REQUIRE_MESSAGE(routes.front().found, routes.front().error);
    CHECK(routes.front().start_is_point);
    CHECK(routes.front().overlay.has_start);
    CHECK(std::abs(routes.front().overlay.start.x - forum.lat) < 1e-9);
    CHECK(!routes.front().legs.empty());
    CHECK(routes.front().legs.front().walk);
    CHECK(has_text(routes.front().legs.front().note, "düz çizgi"));
    CHECK(routes.front().access_walk_m > 0);
    CHECK_FALSE(routes.front().time_note.empty());
    // Harita kadrajı: overlay'de (0,0) gibi bozuk nokta olmamalı.
    for (const auto& p : routes.front().overlay.route) {
        CHECK(p.x >= 40.5);
        CHECK(p.x <= 41.8);
        CHECK(p.y >= 27.5);
        CHECK(p.y <= 30.0);
    }

    {
        app::RouteEndpoint b2;
        b2.has_point = true;
        b2.lat = 41.043000;
        b2.lon = 29.009000;
        b2.label = "Yıldız Teknik Üniversitesi (Beşiktaş)";
        app::RouteOptions o3;
        o3.mode = QueryMode::Fast;
        o3.alternatives = 1;
        const auto r3 = p.routes_endpoints(a, b2, o3);
        REQUIRE(!r3.empty());
        REQUIRE_MESSAGE(r3.front().found, r3.front().error);
        CHECK(r3.front().egress_walk_m < 2000);
        // Her bacak harita üzerinde İstanbul sınırları içinde kalmalı.
        for (const auto& ol : r3.front().overlay.legs)
            for (const auto& q : ol.points) {
                CHECK(q.x >= 40.5);
                CHECK(q.x <= 41.8);
                CHECK(q.y >= 27.5);
                CHECK(q.y <= 30.0);
            }
    }

    // Değişik rota modları da konum uçlarıyla çalışır.
    for (QueryMode mode : {QueryMode::FewestTransfers, QueryMode::FewestWalking,
                           QueryMode::FewestRides}) {
        app::RouteOptions o2;
        o2.mode = mode;
        o2.alternatives = 1;
        const auto r2 = p.routes_endpoints(a, b, o2);
        REQUIRE(!r2.empty());
        CHECK(r2.front().found);
    }
}

TEST_CASE("Su geçişi koruması ve erişilemeyen konum") {
    const auto& p = provider();
    // Kadıköy (Asya) -> Fatih (Avrupa): yürüme ile geçilmez, toplu taşıma gerekir.
    app::RouteEndpoint a;
    a.has_point = true;
    a.lat = 40.9903;
    a.lon = 29.0270;
    a.label = "Kadıköy";
    a.district = "Kadıköy";
    app::RouteEndpoint b;
    b.has_point = true;
    b.lat = 41.0186;
    b.lon = 28.9647;
    b.label = "Fatih";
    b.district = "Fatih";
    app::RouteOptions opt;
    opt.mode = QueryMode::Fast;
    opt.alternatives = 1;
    const auto routes = p.routes_endpoints(a, b, opt);
    REQUIRE(!routes.empty());
    if (routes.front().found) {
        // İlk biniş durağı Asya yakasında olmalı; Avrupa'ya yürüme adayı elenir.
        const app::RouteLeg& first_walk = routes.front().legs.front();
        REQUIRE(first_walk.walk);
        CHECK(first_walk.walk_m <= opt.max_access_walk_m);
    } else {
        CHECK(!routes.front().error.empty());
    }

    // Deniz ortasında durak yok: sahte yürüme/rota üretilmez.
    app::RouteEndpoint sea;
    sea.has_point = true;
    sea.lat = 40.85;
    sea.lon = 28.95;
    sea.label = "Deniz";
    const auto bad = p.routes_endpoints(sea, b, opt);
    REQUIRE(!bad.empty());
    CHECK_FALSE(bad.front().found);
    CHECK(!bad.front().error.empty());
}

TEST_CASE("Arama ve yer indeksi performansı raporlanır") {
    using Clock = std::chrono::steady_clock;
    const auto t0 = Clock::now();
    (void)index().search("kadikoy", places::PlaceFilter::All, 12);
    const double one_ms = std::chrono::duration<double, std::milli>(Clock::now() - t0).count();
    const auto t1 = Clock::now();
    int hits = 0;
    for (int i = 0; i < 50; ++i) hits += static_cast<int>(index().search("forum", places::PlaceFilter::All, 12).size());
    const double avg_ms = std::chrono::duration<double, std::milli>(Clock::now() - t1).count() / 50.0;
    std::printf("Yer indeksi: %zu kayıt, ilk arama %.2f ms, ortalama %.2f ms (%d sonuç)\n",
                index().size(), one_ms, avg_ms, hits);
    CHECK(hits > 0);
}
