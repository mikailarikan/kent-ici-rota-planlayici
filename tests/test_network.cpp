// ============================================================================
// RotaİST — tests/test_network.cpp
// Tam İstanbul ağı (data/network/network.json) üzerinde GERÇEK veri testleri.
//
// Kurallar:
//  * Durak/hat kimlikleri JSON'da gerçekten bulunan kayıtlardır; uydurulmaz.
//  * Beklenen rota önceden sabitlenmez; sonuç, graf/desen verisiyle tutarlılık
//    açısından denetlenir (bacak = desenin bitişik alt dizisi, hat indeksi,
//    aktarma sayısı, geometri varlığı).
//  * Ulaşılamayan durak için rota uydurulmadığı doğrulanır.
// ============================================================================
#define DOCTEST_CONFIG_IMPLEMENT_WITH_MAIN
#include "doctest.h"
#include "transit/network.hpp"
#include "app/full_provider.hpp"

#include <algorithm>
#include <memory>
#include <string>
#include <vector>

using namespace rotaist;

namespace {

// Tam ağ 13,8 MB; testler tek sefer yükler.
const transit::Network& full_network() {
    static std::unique_ptr<transit::Network> net;
    static std::string error;
    if (!net) {
        net = std::make_unique<transit::Network>(
            transit::Network::load("data/network/network.json", &error));
    }
    return *net;
}

// Kaynak veride bazı adlar büyük harf ("ESENLER"), bazıları normal ("Esenler").
bool contains_ci(const std::string& haystack, const std::string& needle) {
    auto lower = [](std::string s) {
        for (char& c : s)
            if (c >= 'A' && c <= 'Z') c = static_cast<char>(c - 'A' + 'a');
        return s;
    };
    return lower(haystack).find(lower(needle)) != std::string::npos;
}

// Bacağın desenle tutarlılığı: desen aynı hatta, duraklar desenin bitişik
// alt dizisi ve sürüş segmenti sayısı indeks farkına eşit olmalı.
bool leg_matches_pattern(const transit::Network& net, const transit::RouteLegPlan& leg) {
    if (leg.pattern < 0 || leg.pattern >= static_cast<int>(net.patterns.size())) return false;
    const transit::Pattern& p = net.patterns[leg.pattern];
    if (p.line != leg.line) return false;
    if (leg.from_index < 0 || leg.to_index < leg.from_index) return false;
    if (leg.to_index >= static_cast<int>(p.stops.size())) return false;
    if (leg.to_index - leg.from_index + 1 != static_cast<int>(leg.stops.size())) return false;
    if (leg.ride_segments != leg.to_index - leg.from_index) return false;
    for (int k = 0; k <= leg.to_index - leg.from_index; ++k) {
        if (p.stops[leg.from_index + k] != leg.stops[k]) return false;
    }
    return true;
}

} // namespace

TEST_CASE("Tam ağ yüklenir") {
    const transit::Network& net = full_network();
    if (!net.ready()) {
        FAIL("data/network/network.json yüklenemedi: " << net.stops.size());
    }
    CHECK(net.lines.size() == 1192);
    CHECK(net.stops.size() == 22737);
    CHECK(net.patterns.size() == 3059);
    CHECK(net.attribution.find("OpenStreetMap") != std::string::npos);
}

TEST_CASE("Tam ağ araması gerçek durakları ve kimlikleri bulur") {
    const transit::Network& net = full_network();
    REQUIRE(net.ready());

    const std::vector<transit::StopSearchHit> hits = net.search("Esenler", 10);
    REQUIRE(!hits.empty());
    for (const transit::StopSearchHit& h : hits) {
        CHECK(h.stop >= 0);
        CHECK(h.stop < static_cast<int>(net.stops.size()));
        CHECK(h.score > 0);
    }
    CHECK(contains_ci(net.stops[hits.front().stop].name, "Esenler"));

    // Tam kimlik araması: JSON'daki gerçek durak kimliği.
    const int by_id = net.find_stop("METRO:M-M1B-S-H-I-05");
    REQUIRE(by_id >= 0);
    const std::vector<transit::StopSearchHit> id_hits =
        net.search("METRO:M-M1B-S-H-I-05", 5);
    REQUIRE(!id_hits.empty());
    CHECK(id_hits.front().stop == by_id);
    CHECK(id_hits.front().kind == MatchKind::ExactId);
}

TEST_CASE("Esenler -> Goztepe gerçek ağda tutarlı rota üretir") {
    const transit::Network& net = full_network();
    REQUIRE(net.ready());

    // Kaynak veride bulunan iki gerçek durak: M1B metrosu ve M4 metrosu.
    const int from = net.find_stop("METRO:M-M1B-S-H-I-05");
    const int to = net.find_stop("METRO:M-M04-S-H-I-05");
    REQUIRE(from >= 0);
    REQUIRE(to >= 0);
    CHECK(from != to);

    transit::RouteQuery q;
    q.mode = QueryMode::Fast;
    q.depart = -1;            // statik süre
    q.alternatives = 1;       // tek rota: alternatif üretimi testin kapsamı dışında
    const transit::RoutePlan plan = net.route(from, to, q);

    REQUIRE(plan.found);
    REQUIRE(!plan.legs.empty());
    CHECK(plan.error.empty());
    CHECK(plan.legs.front().from_stop == from);
    CHECK(plan.legs.back().to_stop == to);
    CHECK(plan.time_sec > 0);
    CHECK(plan.time_sec < 6 * 3600);   // şehir içi üst sınır; süre şişmesi yok

    int ride_legs = 0, transfer_legs = 0, ride_segments = 0;
    std::vector<std::string> used_lines;
    for (const transit::RouteLegPlan& leg : plan.legs) {
        if (leg.transfer) ++transfer_legs;
        if (leg.walk) {
            CHECK(leg.from_stop >= 0);
            CHECK(leg.to_stop >= 0);
            continue;
        }
        if (leg.ride_segments <= 0) continue;
        ++ride_legs;
        ride_segments += leg.ride_segments;

        // Desen/hat tutarlılığı: uydurma bacak yok.
        CHECK(leg_matches_pattern(net, leg));
        REQUIRE(leg.line >= 0);
        REQUIRE(leg.line < static_cast<int>(net.lines.size()));
        const transit::Line& line = net.lines[leg.line];
        CHECK(!line.code.empty());
        CHECK(line.mode == net.lines[net.patterns[leg.pattern].line].mode);
        CHECK(std::find(used_lines.begin(), used_lines.end(), line.code) == used_lines.end());
        used_lines.push_back(line.code);

        // Durak indeksleri gerçekten bu duraklara ait.
        for (int si : leg.stops) {
            REQUIRE(si >= 0);
            REQUIRE(si < static_cast<int>(net.stops.size()));
        }
        CHECK(leg.stops.front() == leg.from_stop);
        CHECK(leg.stops.back() == leg.to_stop);
    }

    CHECK(ride_legs >= 2);                          // M1B ve M4 ayrı hatlar
    CHECK(plan.ride_segments == ride_segments);     // toplam, bacaklarla uyumlu
    CHECK(plan.transfers == ride_legs - 1);         // her yeniden biniş = 1 aktarma
    CHECK(plan.transfers == transfer_legs);         // her aktarma bir bacak olarak görünür
    CHECK(plan.service_point_visits >= ride_legs);
    CHECK(plan.walk_m >= 0);
    CHECK(used_lines.size() >= 2);
}

TEST_CASE("Ulaşılamayan durak için rota uydurulmaz") {
    const transit::Network& net = full_network();
    REQUIRE(net.ready());

    const int from = net.find_stop("METRO:M-M1B-S-H-I-05");
    REQUIRE(from >= 0);

    // Servis deseni olmayan ve rotada kullanılan aktarması olmayan gerçek durak.
    std::vector<char> served(net.stops.size(), 0);
    for (const transit::Pattern& p : net.patterns)
        for (int s : p.stops) served[s] = 1;
    for (const transit::Transfer& t : net.transfers)
        if (t.verified) { served[t.from] = 1; served[t.to] = 1; }
    int isolated = -1;
    for (std::size_t i = 0; i < net.stops.size(); ++i)
        if (!served[i]) { isolated = static_cast<int>(i); break; }
    REQUIRE(isolated >= 0);

    transit::RouteQuery q;
    q.mode = QueryMode::Fast;
    q.alternatives = 1;
    const transit::RoutePlan plan = net.route(from, isolated, q);
    CHECK(!plan.found);
    CHECK(!plan.error.empty());
    // Hata nedeni açıkça "servis deseni yok" olmalı; sessiz boş sonuç değil.
    CHECK(plan.error.find("servis deseni") != std::string::npos);
    CHECK(plan.legs.empty());
    CHECK(plan.ride_segments == 0);
}

TEST_CASE("Aynı başlangıç ve varış durağı rota üretmez") {
    const transit::Network& net = full_network();
    REQUIRE(net.ready());
    const int from = net.find_stop("METRO:M-M1B-S-H-I-05");
    REQUIRE(from >= 0);

    transit::RouteQuery q;
    q.mode = QueryMode::Fast;
    q.alternatives = 1;
    const transit::RoutePlan plan = net.route(from, from, q);
    CHECK(!plan.found);
    CHECK(!plan.error.empty());
    CHECK(plan.legs.empty());
}

TEST_CASE("FullRouteProvider gerçek ağı ortak sözleşmeye doğru çevirir") {
    const transit::Network& net = full_network();
    REQUIRE(net.ready());
    app::FullRouteProvider provider(net);
    REQUIRE(provider.ready());
    CHECK(provider.profile() == app::Profile::Full);
    CHECK(provider.place_count() == static_cast<int>(net.stops.size()));
    CHECK(provider.supports_mode(QueryMode::Fast));
    CHECK(provider.supports_mode(QueryMode::FewestTransfers));
    CHECK_FALSE(provider.supports_mode(QueryMode::Accessible));
    CHECK_FALSE(provider.supports_editing());

    // Arama: transit durak indeksi == provider yer indeksi.
    const std::vector<app::SearchHit> hits = provider.search("Esenler", 5);
    REQUIRE(!hits.empty());
    for (const app::SearchHit& h : hits) {
        REQUIRE(h.place >= 0);
        REQUIRE(h.place < provider.place_count());
        CHECK(provider.place(h.place).name == net.stops[h.place].name);
        CHECK(provider.place(h.place).has_geo);
    }

    const int from = net.find_stop("METRO:M-M1B-S-H-I-05");
    const int to = net.find_stop("METRO:M-M04-S-H-I-05");
    REQUIRE(from >= 0);
    REQUIRE(to >= 0);

    app::RouteOptions opt;
    opt.mode = QueryMode::Fast;
    opt.depart = -1;
    opt.alternatives = 1;
    const std::vector<app::RouteResult> results = provider.routes(from, to, opt);
    REQUIRE(!results.empty());
    const app::RouteResult& r = results.front();
    REQUIRE(r.found);
    CHECK(r.profile == app::Profile::Full);
    CHECK(r.error.empty());
    CHECK(r.overlay.geographic);            // OSM haritası coğrafi koordinat kullanır
    CHECK(r.overlay.has_start);
    CHECK(r.overlay.has_end);
    CHECK(r.overlay.route.size() >= 2);
    CHECK(r.overlay.start.x == doctest::Approx(net.stops[from].point.lat));
    CHECK(r.overlay.start.y == doctest::Approx(net.stops[from].point.lon));
    CHECK(r.overlay.end.x == doctest::Approx(net.stops[to].point.lat));
    CHECK(r.overlay.end.y == doctest::Approx(net.stops[to].point.lon));
    REQUIRE(r.overlay.legs.size() == r.legs.size());

    int geometry_legs = 0;
    for (std::size_t i = 0; i < r.legs.size(); ++i) {
        const app::RouteLeg& leg = r.legs[i];
        const app::OverlayLeg& oleg = r.overlay.legs[i];
        CHECK(leg.from_name == net.stops[leg.from].name);
        CHECK(leg.to_name == net.stops[leg.to].name);
        if (leg.transfer || leg.ride_segments <= 0) continue;
        ++geometry_legs;
        CHECK(!leg.line.empty());
        CHECK(!leg.mode.empty());
        CHECK(oleg.line == leg.line);
        CHECK(oleg.points.size() >= 2);       // düz tek çizgi değil, nokta dizisi
        CHECK(oleg.stop_points.size() >= 2);  // rota üzerindeki duraklar
        CHECK(oleg.has_from_to);
        // Durak koordinatları gerçek duraklarla eşleşir.
        CHECK(oleg.stop_points.front().x == doctest::Approx(net.stops[leg.from].point.lat));
        CHECK(oleg.stop_points.back().x == doctest::Approx(net.stops[leg.to].point.lat));
    }
    CHECK(geometry_legs >= 2);
    CHECK(r.transfers >= 1);

    // Desteklenmeyen mod: uydurma sonuç değil, açık hata.
    app::RouteOptions bad = opt;
    bad.mode = QueryMode::Accessible;
    const std::vector<app::RouteResult> acc = provider.routes(from, to, bad);
    REQUIRE(!acc.empty());
    CHECK_FALSE(acc.front().found);
    CHECK(!acc.front().error.empty());
}

TEST_CASE("FullRouteProvider ağ yüklenmediğinde sessizce rota üretmez") {
    transit::Network empty;
    app::FullRouteProvider provider(empty, "test: ağ yok");
    CHECK_FALSE(provider.ready());
    CHECK(!provider.error().empty());
    app::RouteOptions opt;
    const std::vector<app::RouteResult> results = provider.routes(0, 1, opt);
    REQUIRE(!results.empty());
    CHECK_FALSE(results.front().found);
    CHECK_FALSE(results.front().error.empty());
    CHECK(provider.search("Esenler").empty());
}

TEST_CASE("Arama rotalanabilir durakları öne alır, desensiz kaydı gizlemez") {
    const transit::Network& net = full_network();
    REQUIRE(net.ready());

    const std::vector<transit::StopSearchHit> hits = net.search("Esenler", 10);
    REQUIRE(!hits.empty());
    bool seen_unserved = false;
    for (const auto& h : hits) {
        CHECK(h.routable == net.stop_routable(h.stop));
        if (!h.routable) seen_unserved = true;
        else CHECK_FALSE(seen_unserved);   // desene bağlı olan önce gelmeli
    }

    // Yalnız hizmet dışı durakların taşıdığı bir ad bul: sonuç yine döner,
    // ama rotalanamaz olarak işaretlenir.
    int only_unserved = -1;
    for (int i = 0; i < static_cast<int>(net.stops.size()) && only_unserved < 0; ++i) {
        if (net.stops[i].service_status != transit::ServiceStatus::NoServicePattern) continue;
        const auto h = net.search(net.stops[i].name, 10);
        bool any_served = false;
        for (const auto& x : h) any_served = any_served || x.routable;
        if (!h.empty() && !any_served) only_unserved = i;
    }
    REQUIRE(only_unserved >= 0);
    app::FullRouteProvider provider(net, "");
    const app::PlaceInfo p = provider.place(only_unserved);
    CHECK_FALSE(p.routable);
    CHECK_FALSE(provider.routable_place(only_unserved));
    CHECK(provider.routable_place(net.find_stop("METRO:M-M1B-S-H-I-05")));
}

TEST_CASE("Gerçek rotada aktarma bacakları kaynak sınıfını taşır") {
    const transit::Network& net = full_network();
    REQUIRE(net.ready());
    const int from = net.find_stop("METRO:M-M1B-S-H-I-05");
    const int to = net.find_stop("METRO:M-M04-S-H-I-05");
    REQUIRE(from >= 0);
    REQUIRE(to >= 0);

    transit::RouteQuery q;
    q.mode = QueryMode::Fast;
    q.alternatives = 1;
    const transit::RoutePlan plan = net.route(from, to, q);
    REQUIRE(plan.found);

    int transfer_legs = 0;
    for (const auto& leg : plan.legs) {
        if (!leg.walk) continue;
        ++transfer_legs;
        CHECK(leg.transfer_confidence != transit::TransferConfidence::Unknown);
        // Not, güven sınıfını olduğu gibi yazar; \"doğrulanmış aktarma\" denmez.
        CHECK(leg.note.rfind(transit::transfer_confidence_label(leg.transfer_confidence), 0) == 0);
        CHECK(leg.note.find("Doğrulanmış aktarma") == std::string::npos);
    }
    CHECK(transfer_legs >= 1);

    // Bu rotadaki aktarmalar resmî listeden gelir.
    CHECK(plan.legs.size() >= 2);
}
