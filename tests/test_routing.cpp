// ============================================================================
// RotaİST — tests/test_routing.cpp
// Aşama 5.1: Fast yönlendirme maliyet modeli, GTFS servis alanlarının
// yönlendirmede kullanımı ve hafta günü/tarih davranışı için kalıcı testler.
//
// İlkeler:
//  * Beklenen hat zinciri hard-code edilmez; sonuç, gerçek desen verisiyle
//    (bacak = desenin bitişik alt dizisi, bağlantı = aktarma kaydı) denetlenir.
//  * Sadece "rota bulundu" değil; bacak sırası, aktarma süreleri ve süre
//    tutarlılığı doğrulanır.
//  * Testler veri/ algoritma davranışını kilitler; rota kuralı değildir.
// ============================================================================
#define DOCTEST_CONFIG_IMPLEMENT_WITH_MAIN
#include "doctest.h"
#include "transit/network.hpp"
#include "app/full_provider.hpp"

#include <algorithm>
#include <cmath>
#include <memory>
#include <string>
#include <vector>

using namespace rotaist;

namespace {

const transit::Network& full_network() {
    static std::unique_ptr<transit::Network> net;
    static std::string error;
    if (!net) {
        net = std::make_unique<transit::Network>(
            transit::Network::load("data/network/network.json", &error));
    }
    return *net;
}

int top_routable(const transit::Network& net, const std::string& query) {
    for (const auto& h : net.search(query, 10))
        if (h.routable) return h.stop;
    return -1;
}

int line_by_code(const transit::Network& net, const std::string& code) {
    for (std::size_t i = 0; i < net.lines.size(); ++i)
        if (net.lines[i].code == code) return static_cast<int>(i);
    return -1;
}

// Hattın en uzun deseni: hattın uçtan uca güzergâhı.
int longest_pattern(const transit::Network& net, int line) {
    int best = -1;
    std::size_t best_n = 0;
    for (std::size_t p = 0; p < net.patterns.size(); ++p) {
        if (net.patterns[p].line != line) continue;
        if (net.patterns[p].stops.size() > best_n) {
            best_n = net.patterns[p].stops.size();
            best = static_cast<int>(p);
        }
    }
    return best;
}

bool leg_matches_pattern(const transit::Network& net, const transit::RouteLegPlan& leg) {
    if (leg.pattern < 0 || leg.pattern >= static_cast<int>(net.patterns.size())) return false;
    const transit::Pattern& p = net.patterns[leg.pattern];
    if (p.line != leg.line) return false;
    if (leg.from_index < 0 || leg.to_index < leg.from_index) return false;
    if (leg.to_index >= static_cast<int>(p.stops.size())) return false;
    if (leg.to_index - leg.from_index + 1 != static_cast<int>(leg.stops.size())) return false;
    if (leg.ride_segments != leg.to_index - leg.from_index) return false;
    for (int k = 0; k <= leg.to_index - leg.from_index; ++k)
        if (p.stops[leg.from_index + k] != leg.stops[k]) return false;
    return true;
}

// Bacak sırası ve aktarma bütünlüğünü denetler. Her bacak bir öncekinin
// bittiği duraktan başlamalı; her yeniden biniş bir aktarma olmalı.
void validate_plan(const transit::Network& net, const transit::RoutePlan& plan,
                   int from, int to) {
    REQUIRE(plan.found);
    REQUIRE(!plan.legs.empty());
    CHECK(plan.legs.front().from_stop == from);
    CHECK(plan.legs.back().to_stop == to);

    int prev_stop = from;
    int rides = 0;
    int transfers = 0;
    int sum_sec = 0;
    for (const auto& leg : plan.legs) {
        CHECK(leg.from_stop == prev_stop);
        if (leg.walk) {
            CHECK(leg.walk_m >= 0);
            if (leg.to_stop == leg.from_stop) CHECK(leg.walk_m == 0);
            sum_sec += leg.travel_sec;
            prev_stop = leg.to_stop;
            continue;
        }
        if (leg.transfer) {
            // Aynı durakta aktarma bacagı: yürüme kenarı olmadan yeniden biniş.
            CHECK(leg.from_stop == leg.to_stop);
            CHECK(leg.note.find("Aynı durakta aktarma") != std::string::npos);
            continue;
        }
        if (leg.ride_segments <= 0) continue;
        ++rides;
        CHECK(leg_matches_pattern(net, leg));
        CHECK(leg.stops.front() == leg.from_stop);
        CHECK(leg.stops.back() == leg.to_stop);
        sum_sec += leg.wait_sec + leg.travel_sec;
        prev_stop = leg.to_stop;
        if (rides > 1) {
            ++transfers;
            // Fast/aktarma maliyeti: yeniden biniş bedava değildir. Bekleme
            // en az araç değiştirme süresini (120 s) içerir.
            CHECK(leg.wait_sec >= 120);
            CHECK(leg.transfer_overhead_sec == 120);
        }
    }
    CHECK(rides > 0);
    CHECK(plan.ride_segments > 0);
    const int expected_transfers = rides - 1;
    CHECK(plan.transfers == expected_transfers);
    CHECK(plan.transfers == transfers);
    CHECK(plan.time_sec == sum_sec);
    CHECK(plan.time_sec > 0);
}

transit::RoutePlan route_fast(const transit::Network& net, int from, int to,
                             const std::string& date = "", int max_walk_m = 5000) {
    transit::RouteQuery q;
    q.mode = QueryMode::Fast;
    q.depart = -1;
    q.alternatives = 1;
    q.service_date = date;
    q.max_walk_m = max_walk_m;
    return net.route(from, to, q);
}

} // namespace

// ---------------------------------------------------------------------------
// 1) Bilinen aşırı aktarma hatası: Fast, doğrudan hattı gereksiz aktarmalarla
//    "iyileştirmemeli". 500T ve SG-2 uçtan uca doğrudan gitmelidir.
// ---------------------------------------------------------------------------
TEST_CASE("Fast modu 500T ve SG-2 uçtan uca doğrudan hattı seçer") {
    const transit::Network& net = full_network();
    REQUIRE(net.ready());
    for (const char* code : {"500T", "SG-2"}) {
        CAPTURE(code);
        const int line = line_by_code(net, code);
        REQUIRE(line >= 0);
        const int pi = longest_pattern(net, line);
        REQUIRE(pi >= 0);
        const transit::Pattern& p = net.patterns[pi];
        const int from = p.stops.front();
        const int to = p.stops.back();
        int direct_sec = 0;
        for (int sec : p.edge_sec) {
            REQUIRE(sec >= 0);
            direct_sec += sec;
        }

        const transit::RoutePlan plan = route_fast(net, from, to);
        validate_plan(net, plan, from, to);
        CHECK(plan.transfers == 0);
        const int direct_segments = static_cast<int>(p.stops.size()) - 1;
        CHECK(plan.ride_segments == direct_segments);
        // Doğrudan hattın ortalama beklemesi dahil alternatifinden daha yavaş
        // olamaz; Fast'in amacı gerçek süredir.
        const int direct_wait = p.headway_sec > 0 ? p.headway_sec / 2 : 0;
        CHECK(plan.time_sec <= direct_sec + direct_wait + 60);
        CHECK(plan.time_estimated);   // bekleme sıklıktan türetildi
        // İlk bekleme, seçilen desenin kaynaklı sıklığının yarısı olmalı.
        const int chosen = plan.legs.front().pattern;
        REQUIRE(chosen >= 0);
        CHECK(plan.legs.front().wait_sec == net.patterns[chosen].headway_sec / 2);
    }
}

// ---------------------------------------------------------------------------
// 2) Dört uzun hat: Fast ile Az Aktarma karşılaştırması ve süre tutarlılığı.
// ---------------------------------------------------------------------------
TEST_CASE("Fast ve FewestTransfers dört uzun hatta tutarlı ve gerekçeli sonuç verir") {
    const transit::Network& net = full_network();
    REQUIRE(net.ready());
    for (const char* code : {"500T", "34AS", "E-3", "SG-2"}) {
        CAPTURE(code);
        const int line = line_by_code(net, code);
        REQUIRE(line >= 0);
        const int pi = longest_pattern(net, line);
        REQUIRE(pi >= 0);
        const transit::Pattern& p = net.patterns[pi];
        const int from = p.stops.front();
        const int to = p.stops.back();
        int direct_sec = 0;
        for (int sec : p.edge_sec) direct_sec += sec;
        const int wait_direct = p.headway_sec > 0 ? p.headway_sec / 2 : 0;

        const transit::RoutePlan fast = route_fast(net, from, to);
        validate_plan(net, fast, from, to);
        // Fast, doğrudan hattı beklemekten daha yavaş bir rota seçmemeli.
        CHECK(fast.time_sec <= direct_sec + wait_direct + 60);

        transit::RouteQuery q;
        q.mode = QueryMode::FewestTransfers;
        q.depart = -1;
        q.alternatives = 1;
        const transit::RoutePlan fewest = net.route(from, to, q);
        validate_plan(net, fewest, from, to);
        CHECK(fewest.transfers <= fast.transfers);
        CHECK(fast.time_sec <= fewest.time_sec);
        // Az aktarma modu tanım gereği en az aktarmalı çözümü verir.
        CHECK(fewest.transfers == 0);
    }
}

// ---------------------------------------------------------------------------
// 3) Aşama 5'in dokuz rota senaryosu: kalıcı yapısal doğrulama.
// ---------------------------------------------------------------------------
TEST_CASE("Dokuz gerçek rota senaryosu bacak/aktarma sırasıyla tutarlıdır") {
    const transit::Network& net = full_network();
    REQUIRE(net.ready());
    struct Scenario { const char* from; const char* to; };
    const Scenario scenarios[] = {
        {"ESENLER", "GÖZTEPE"},
        {"TAKSİM", "KADIKÖY"},
        {"HAREM", "SÖĞÜTLÜÇEŞME"},
        {"SABİHA GÖKÇEN", "KADIKÖY"},
        {"HAREM", "TAKSİM"},
        {"ÜSKÜDAR", "BAKIRKÖY"},
        {"BAKIRKÖY", "KADIKÖY"},
        {"PENDİK", "LEVENT"},
        {"AVCILAR", "SÖĞÜTLÜÇEŞME"},
    };
    for (const auto& sc : scenarios) {
        CAPTURE(std::string(sc.from));
        CAPTURE(std::string(sc.to));
        const int from = top_routable(net, sc.from);
        const int to = top_routable(net, sc.to);
        REQUIRE(from >= 0);
        REQUIRE(to >= 0);
        REQUIRE(from != to);
        const transit::RoutePlan plan = route_fast(net, from, to);
        validate_plan(net, plan, from, to);
        CHECK(plan.time_sec < 4 * 3600);
    }
}

// ---------------------------------------------------------------------------
// 3b) Dokuz ulaşım türü: gerçek durak kimlikleriyle uçtan uca rota.
//     Hat kodları sabitlenmez; tür, gerçek desen ve durak kimliği kullanılır.
// ---------------------------------------------------------------------------
TEST_CASE("Dokuz ulaşım türü gerçek durak kimlikleriyle rotalanır") {
    const transit::Network& net = full_network();
    REQUIRE(net.ready());
    for (const char* mode : {"metro", "marmaray", "metrobus", "bus", "tram",
                             "ferry", "funicular", "cable_car", "airport_bus"}) {
        CAPTURE(std::string(mode));
        int pi = -1;
        std::size_t best_n = 0;
        for (std::size_t i = 0; i < net.patterns.size(); ++i) {
            const auto& p = net.patterns[i];
            if (net.lines[p.line].mode != mode) continue;
            if (p.stops.size() < 2) continue;
            // Süresi bilinmeyen (edge_sec boş/None) desenle rota kanıtlanamaz.
            if (p.edge_sec.size() + 1 != p.stops.size()) continue;
            bool times_known = true;
            for (int sec : p.edge_sec) if (sec <= 0) times_known = false;
            if (!times_known) continue;
            if (p.stops.size() > best_n) { best_n = p.stops.size(); pi = static_cast<int>(i); }
        }
        REQUIRE(pi >= 0);
        const auto& p = net.patterns[pi];
        const int from = p.stops.front();
        // Halka hatta başlangıç bitişe eşit olabilir; farklı bir durak seç.
        int to = p.stops.back();
        if (to == from)
            for (int s : p.stops)
                if (s != from) { to = s; break; }
        REQUIRE(from != to);
        const transit::RoutePlan plan = route_fast(net, from, to);
        validate_plan(net, plan, from, to);
        bool used_mode = false;
        for (const auto& leg : plan.legs) {
            if (leg.walk || leg.ride_segments <= 0) continue;
            CHECK(leg_matches_pattern(net, leg));
            if (net.lines[leg.line].mode == mode) used_mode = true;
        }
        CHECK(used_mode);
        CHECK(plan.time_sec > 0);
    }

    // Kayıtlı bir aktarma iki farklı türü birleştiriyorsa iki türü de kullanan
    // bir rota kurulabilmeli. Aktarma uydurulmaz; verified kayıt kullanılır.
    auto neighbor_on_mode = [&](int stop, const std::string& mode) -> int {
        for (const auto& p : net.patterns) {
            if (net.lines[p.line].mode != mode) continue;
            for (std::size_t k = 0; k + 1 < p.stops.size(); ++k) {
                if (p.stops[k] == stop) return p.stops[k + 1];
                if (p.stops[k + 1] == stop) return p.stops[k];
            }
        }
        return -1;
    };
    int mfrom = -1, mto = -1;
    for (const auto& t : net.transfers) {
        if (!t.verified || t.walk_m > 5000) continue;
        if (t.from < 0 || t.to < 0) continue;
        if (t.from >= static_cast<int>(net.stops.size()) ||
            t.to >= static_cast<int>(net.stops.size())) continue;
        const auto& a = net.stops[t.from].modes;
        const auto& b = net.stops[t.to].modes;
        if (a.empty() || b.empty() || a[0] == b[0]) continue;
        const int sa = neighbor_on_mode(t.from, a[0]);
        const int sb = neighbor_on_mode(t.to, b[0]);
        if (sa >= 0 && sb >= 0 && sa != sb) { mfrom = sa; mto = sb; break; }
    }
    REQUIRE(mfrom >= 0);
    const transit::RoutePlan multi = route_fast(net, mfrom, mto);
    validate_plan(net, multi, mfrom, mto);
    std::string first_mode, second_mode;
    for (const auto& leg : multi.legs) {
        if (leg.walk || leg.ride_segments <= 0) continue;
        const std::string& m = net.lines[leg.line].mode;
        if (first_mode.empty()) first_mode = m;
        else if (m != first_mode) second_mode = m;
    }
    CHECK_FALSE(first_mode.empty());
    CHECK_FALSE(second_mode.empty());
}

// ---------------------------------------------------------------------------
// 4) GTFS servis alanlarının yönlendirme zinciri.
// ---------------------------------------------------------------------------
TEST_CASE("GTFS servis alanları JSON'dan modele ve rota kararına taşınır") {
    const transit::Network& net = full_network();
    REQUIRE(net.ready());
    CHECK(net.service_calendar_available);

    const int line = line_by_code(net, "500T");
    REQUIRE(line >= 0);
    const int pi = longest_pattern(net, line);
    REQUIRE(pi >= 0);
    const transit::Pattern& p = net.patterns[pi];

    // 1) JSON alanları modelde var.
    CHECK(p.service_ids.size() >= 2);
    CHECK(!p.trips_by_service.empty());
    CHECK(!p.headway_by_service.empty());
    CHECK(p.headway_basis == "reference_date_service");
    CHECK(p.service_start == "2026-03-16");
    CHECK(p.service_end == "2026-12-31");
    CHECK(p.service_valid);
    CHECK(net.pattern_trips_on_day(pi, 2) > 0);   // Çarşamba

    // 2) service_id -> gün eşlemesi manifest takviminden türetildi.
    CHECK(p.service_info_known);
    CHECK(p.service_days[2]);                     // hafta içi
    CHECK(p.service_days[5]);                     // cumartesi
    CHECK(p.service_days[6]);                     // pazar
    CHECK(p.reference_service_days[2]);           // referans servis hafta içi

    // 3) trips_by_service gün seçiminde kullanılıyor: Cumartesi seferleri
    //    JSON'daki "6" servisinin sefer sayısına eşit olmalı.
    auto sat = p.trips_by_service.find("6");
    REQUIRE(sat != p.trips_by_service.end());
    CHECK(net.pattern_trips_on_day(pi, 5) == sat->second);
    CHECK(net.pattern_trips_on_day(pi, 5) != net.pattern_trips_on_day(pi, 2));

    // 4) headway_by_service gün bazlı beklemeye dönüşüyor.
    auto hw0 = p.headway_by_service.find("0");
    REQUIRE(hw0 != p.headway_by_service.end());
    CHECK(net.pattern_headway_on_day(pi, 2) == hw0->second);
    CHECK(net.pattern_headway_on_day(pi, -1) == p.headway_sec);

    // 5) first_dep / last_dep yönlendirmede gerçekten kullanılıyor.
    int wait = -1;
    bool known = false, est = false;
    REQUIRE(net.pattern_wait_seconds(pi, 0, p.first_dep / 60, "", wait, known, est));
    CHECK(wait == 0);
    CHECK_FALSE(est);                             // tarife saati, tahmin değil
    REQUIRE(net.pattern_wait_seconds(pi, 0, p.first_dep / 60 - 60, "", wait, known, est));
    CHECK(wait == 3600);
    CHECK_FALSE(net.pattern_wait_seconds(pi, 0, p.last_dep / 60 + 30, "", wait, known, est));

    // 6) service_range dışındaki tarih aktif sayılmaz.
    CHECK(net.pattern_active_on_date(pi, "2026-12-08"));   // Salı
    CHECK_FALSE(net.pattern_active_on_date(pi, "2027-06-01"));
}

// ---------------------------------------------------------------------------
// 5) Hafta içi / cumartesi / pazar ve bilinmeyen servis.
// ---------------------------------------------------------------------------
TEST_CASE("Hafta günlerine göre servis seçimi doğru çalışır") {
    const transit::Network& net = full_network();
    REQUIRE(net.ready());

    // Yalnız pazar günü çalışan gerçek desen: cumartesi ve hafta içi seçilmemeli.
    int sunday_only = -1;
    for (std::size_t i = 0; i < net.patterns.size() && sunday_only < 0; ++i) {
        const auto& p = net.patterns[i];
        if (p.service_ids.size() == 1 && p.service_ids[0] == "7" &&
            p.stops.size() > 10 && p.trips_by_service.count("7"))
            sunday_only = static_cast<int>(i);
    }
    REQUIRE(sunday_only >= 0);
    CHECK(net.pattern_active_on_date(sunday_only, "2026-12-13"));   // Pazar
    CHECK_FALSE(net.pattern_active_on_date(sunday_only, "2026-12-12"));  // Cumartesi
    CHECK_FALSE(net.pattern_active_on_date(sunday_only, "2026-12-09"));  // Çarşamba

    // Tarihli rota yalnız o gün aktif desenleri kullanır.
    const int from = top_routable(net, "AVCILAR");
    const int to = top_routable(net, "SÖĞÜTLÜÇEŞME");
    REQUIRE(from >= 0);
    REQUIRE(to >= 0);
    for (const char* date : {"2026-12-08", "2026-12-12", "2026-12-13"}) {
        CAPTURE(date);
        const transit::RoutePlan plan = route_fast(net, from, to, date);
        validate_plan(net, plan, from, to);
        for (const auto& leg : plan.legs) {
            if (leg.walk || leg.ride_segments <= 0) continue;
            CHECK(net.pattern_active_on_date(leg.pattern, date));
        }
    }

    // Takvim kapsamı dışındaki tarihte servis aktif sayılmaz.
    const transit::RoutePlan outside = route_fast(net, from, to, "2027-06-01");
    CHECK_FALSE(outside.found);
    CHECK(outside.error.find("tarihinde") != std::string::npos);
    CHECK(outside.legs.empty());

    // Takvimi olmayan mod (ör. metro B1, 2024 GTFS) tarih verildiğinde
    // "o gün aktif" sayılmaz.
    int metro_no_calendar = -1;
    for (std::size_t i = 0; i < net.patterns.size() && metro_no_calendar < 0; ++i)
        if (net.patterns[i].service_ids.empty() &&
            net.lines[net.patterns[i].line].mode == "metro")
            metro_no_calendar = static_cast<int>(i);
    REQUIRE(metro_no_calendar >= 0);
    CHECK_FALSE(net.pattern_active_on_date(metro_no_calendar, "2026-12-08"));

    // Geçersiz tarih sessizce yok sayılmaz.
    const transit::RoutePlan invalid = route_fast(net, from, to, "08.12.2026");
    CHECK_FALSE(invalid.found);
    CHECK(invalid.error.find("geçersiz") != std::string::npos);
}

// ---------------------------------------------------------------------------
// 6) Aktarma güvenliği: kayıtlı olmayan/yürüme sınırını aşan bağlantı
//    kullanılmaz; desensiz durak için rota uydurulmaz.
// ---------------------------------------------------------------------------
TEST_CASE("2024 GTFS raylı tarifesi 2024 tarihli rotada kullanılır, 2026'da kullanılmaz") {
    const transit::Network& net = full_network();
    REQUIRE(net.ready());

    const int line = line_by_code(net, "M1A");
    REQUIRE(line >= 0);
    const int pi = longest_pattern(net, line);
    REQUIRE(pi >= 0);
    const transit::Pattern& p = net.patterns[pi];
    REQUIRE(p.stops.size() >= 2);
    const int from = p.stops.front();
    const int to = p.stops.back();
    REQUIRE(net.pattern_active_on_date(pi, "2024-12-09"));
    CHECK_FALSE(net.pattern_active_on_date(pi, "2026-12-08"));

    const transit::RoutePlan plan_2024 = route_fast(net, from, to, "2024-12-09");
    REQUIRE(plan_2024.found);
    validate_plan(net, plan_2024, from, to);
    bool used_m1a = false;
    for (const auto& leg : plan_2024.legs) {
        if (leg.walk || leg.ride_segments <= 0) continue;
        CHECK(net.pattern_active_on_date(leg.pattern, "2024-12-09"));
        if (leg.line == line) used_m1a = true;
    }
    CHECK(used_m1a);

    // 2026 tarihinde 2024 tarifeli raylı desen seçilemez; rota bulunursa
    // yalnız güncel takvimi olan desenlerden oluşmalıdır.
    const transit::RoutePlan plan_2026 = route_fast(net, from, to, "2026-12-08");
    if (plan_2026.found) {
        for (const auto& leg : plan_2026.legs) {
            if (leg.walk || leg.ride_segments <= 0) continue;
            CHECK(net.patterns[leg.pattern].time_basis.find("rail_schedule") == std::string::npos);
            CHECK(net.pattern_active_on_date(leg.pattern, "2026-12-08"));
        }
    }
}

TEST_CASE("Aktarma bağlantıları kayıtlı ve yürüme sınırına uygundur") {
    const transit::Network& net = full_network();
    REQUIRE(net.ready());
    const int from = top_routable(net, "AVCILAR");
    const int to = top_routable(net, "SÖĞÜTLÜÇEŞME");
    REQUIRE(from >= 0);
    REQUIRE(to >= 0);

    const transit::RoutePlan plan = route_fast(net, from, to);
    REQUIRE(plan.found);
    for (const auto& leg : plan.legs) {
        if (!leg.walk) continue;
        CHECK(leg.walk_m > 0);
        bool recorded = false;
        for (const auto& t : net.transfers) {
            if (!t.verified || t.walk_m != leg.walk_m) continue;
            if ((t.from == leg.from_stop && t.to == leg.to_stop) ||
                (t.from == leg.to_stop && t.to == leg.from_stop))
                recorded = true;
        }
        CHECK(recorded);
    }

    // Yürüme sınırı 0: yürüme kenarı kullanılmamalı.
    const transit::RoutePlan no_walk = route_fast(net, from, to, "", 0);
    validate_plan(net, no_walk, from, to);
    for (const auto& leg : no_walk.legs) CHECK_FALSE(leg.walk);

    // Desensiz durak: rota üretilmez, hata açık.
    int isolated = -1;
    for (int i = 0; i < static_cast<int>(net.stops.size()); ++i)
        if (net.stops[i].service_status == transit::ServiceStatus::NoServicePattern) {
            isolated = i;
            break;
        }
    REQUIRE(isolated >= 0);
    const transit::RoutePlan bad = route_fast(net, from, isolated);
    CHECK_FALSE(bad.found);
    CHECK(bad.error.find("servis deseni") != std::string::npos);
}

// ---------------------------------------------------------------------------
// 7) RouteProvider sözleşmesi: tarih ve süre notu yanlış tarife iddia etmez.
// ---------------------------------------------------------------------------
TEST_CASE("FullRouteProvider tarihli sorguyu ve süre notunu doğru taşır") {
    const transit::Network& net = full_network();
    REQUIRE(net.ready());
    app::FullRouteProvider provider(net);
    REQUIRE(provider.ready());

    const int from = top_routable(net, "AVCILAR");
    const int to = top_routable(net, "SÖĞÜTLÜÇEŞME");
    REQUIRE(from >= 0);
    REQUIRE(to >= 0);
    app::RouteOptions opt;
    opt.mode = QueryMode::Fast;
    opt.depart = -1;
    opt.alternatives = 1;
    opt.service_date = "2026-12-08";
    const auto results = provider.routes(from, to, opt);
    REQUIRE(!results.empty());
    const auto& r = results.front();
    REQUIRE(r.found);
    REQUIRE(!r.legs.empty());
    CHECK(r.time_note.find("2026-12-08") != std::string::npos);
    CHECK(r.time_note.find("tarife saati değil") != std::string::npos);
    CHECK(r.overlay.geographic);
}
