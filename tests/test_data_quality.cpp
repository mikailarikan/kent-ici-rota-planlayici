// ============================================================================
// RotaİST — tests/test_data_quality.cpp
// Gerçek İstanbul ağı (data/network/network.json) üzerinde VERİ KALİTESİ
// testleri. Yalnız sayı eşleşmesi değil, yapısal denetim yapılır:
//   * kimlik benzersizliği ve referans bütünlüğü,
//   * hizmet durumu / rotalanabilirlik,
//   * hat kodu çakışmalarının kimliği bozmaması,
//   * aktarma güven sınıfları ve mesafe–süre tutarlılığı,
//   * geometri ve süre kalitesi sınıfları,
//   * kaynak/lisans/ilçe alanlarının gerçek durumu (eksikler gizlenmez).
// Veri dosyası DEĞİŞTİRİLMEZ; sınıflar yükleme sırasında türetilir.
// ============================================================================
#define DOCTEST_CONFIG_IMPLEMENT_WITH_MAIN
#include "doctest.h"
#include "app/full_provider.hpp"
#include "transit/network.hpp"

#include "nlohmann/json.hpp"

#include <algorithm>
#include <filesystem>
#include <fstream>
#include <map>
#include <memory>
#include <set>
#include <string>
#include <vector>

using namespace rotaist;

namespace {

const transit::Network& N() {
    static std::unique_ptr<transit::Network> net;
    static std::string error;
    if (!net) {
        net = std::make_unique<transit::Network>(
            transit::Network::load("data/network/network.json", &error));
    }
    return *net;
}

constexpr double kIstanbulLatMin = 40.70;
constexpr double kIstanbulLatMax = 41.70;
constexpr double kIstanbulLonMin = 27.90;
constexpr double kIstanbulLonMax = 29.96;

int count_stops(transit::ServiceStatus s) {
    int n = 0;
    for (const auto& st : N().stops) n += st.service_status == s ? 1 : 0;
    return n;
}

int count_geometry(transit::GeometryQuality g) {
    int n = 0;
    for (const auto& p : N().patterns) n += p.geometry_quality == g ? 1 : 0;
    return n;
}

int count_time(transit::TimeQuality t) {
    int n = 0;
    for (const auto& p : N().patterns) n += p.time_quality == t ? 1 : 0;
    return n;
}

}  // namespace

// ---------------------------------------------------------------- 1. Kimlik

TEST_CASE("Şema: kimlikler benzersiz, tüm referanslar geçerli") {
    const auto& net = N();
    REQUIRE(net.ready());

    std::set<std::string> stop_ids, line_ids;
    for (const auto& s : net.stops) {
        CHECK(!s.id.empty());
        CHECK(stop_ids.insert(s.id).second);       // durak id mükerrer değil
    }
    for (const auto& l : net.lines) {
        CHECK(!l.id.empty());
        CHECK(line_ids.insert(l.id).second);       // hat id mükerrer değil
    }
    CHECK(stop_ids.size() == net.stops.size());
    CHECK(line_ids.size() == net.lines.size());

    for (const auto& p : net.patterns) {
        CHECK(!p.id.empty());
        REQUIRE(p.line >= 0);
        REQUIRE(p.line < static_cast<int>(net.lines.size()));
        CHECK(p.stops.size() >= 2);
        // edge_sec/cum_sec boyutları durak sayısıyla tutarlı olmalı.
        CHECK(p.edge_sec.size() == p.stops.size() - 1);
        CHECK(p.cum_sec.size() == p.stops.size());
        // Her durak indeksi gerçek bir durağa işaret eder.
        for (int si : p.stops) {
            REQUIRE(si >= 0);
            REQUIRE(si < static_cast<int>(net.stops.size()));
        }
        // Geometri sınıfı ile shape_kind tutarlı; boş geometri yok.
        CHECK(!p.shape.empty());
        if (p.shape_kind == "official_route_geometry")
            CHECK(p.geometry_quality == transit::GeometryQuality::Official);
        else if (p.shape_kind == "gtfs_shape_2024")
            CHECK(p.geometry_quality == transit::GeometryQuality::Gtfs2024);
        else if (p.shape_kind == "stop_polyline")
            CHECK(p.geometry_quality == transit::GeometryQuality::StopPolyline);
        else if (p.shape_kind == "stop_polyline_schematic")
            CHECK(p.geometry_quality == transit::GeometryQuality::Schematic);
        // Durak noktalarından üretilen geometri, durak sayısıyla birebir olmalı.
        if (p.geometry_quality == transit::GeometryQuality::StopPolyline ||
            p.geometry_quality == transit::GeometryQuality::Schematic) {
            CHECK(p.shape.size() == p.stops.size());
        }
    }

    // Aynı desen id'sini paylaşan 9 vapur grubu: aynı hat, yön, durak dizisi
    // ve edge_sec. Ancak trips / ilk-son kalkış / headsign alanları farklı;
    // bunlar farklı sefer pencereleri (service_id) aynı rota kimliği altında
    // birleşmiş varyantlardır. Tam kopya olmadıkları için SİLİNMEZ.
    std::map<std::string, std::vector<int>> by_id;
    for (int i = 0; i < static_cast<int>(net.patterns.size()); ++i)
        by_id[net.patterns[i].id].push_back(i);
    int dup_groups = 0;
    int dup_members = 0;
    for (const auto& [id, idxs] : by_id) {
        if (idxs.size() < 2) continue;
        ++dup_groups;
        dup_members += static_cast<int>(idxs.size());
        const auto& a = net.patterns[idxs.front()];
        bool schedule_differs = false;
        for (int i : idxs) {
            const auto& b = net.patterns[i];
            CHECK(b.line == a.line);
            CHECK(b.direction == a.direction);
            CHECK(b.stops == a.stops);
            CHECK(b.source_id == a.source_id);
            // edge_sec çoğu grupta aynı, 836'da farklı: bu yüzden eşitlik
            // şartı değil, yalnız "aynı durak dizisi" şartı vardır.
            CHECK(net.lines[b.line].mode == "ferry");
            // Sefer varyantı kanıtı: en az bir zaman/başlık alanı farklı.
            if (b.trips != a.trips || b.first_dep != a.first_dep ||
                b.last_dep != a.last_dep || b.headway_sec != a.headway_sec ||
                b.headsign != a.headsign)
                schedule_differs = true;
            // Aynı durak dizisi işaretlenir; bu silme gerekçesi değildir.
            CHECK(net.pattern_same_stop_sequence(i));
        }
        CHECK(schedule_differs);
    }
    CHECK(dup_groups == 9);
    CHECK(dup_members == 18);
    CHECK(net.duplicate_stop_sequence_groups() >= 9);
}

// --------------------------------------------------------- 2. Hizmet durumu

TEST_CASE("Servis deseni ilişkisi: bağlı ve bağsız duraklar ayrılır, silinmez") {
    const auto& net = N();
    REQUIRE(net.ready());

    // Sınıf adları "hizmette/hizmet dışı" değildir: gerçek aktiflik
    // bağımsız kaynaktan doğrulanmadığı için yalnız desen ilişkisi söylenir.
    CHECK(count_stops(transit::ServiceStatus::InServicePattern) == 14445);
    CHECK(count_stops(transit::ServiceStatus::NoServicePattern) == 8292);
    CHECK(count_stops(transit::ServiceStatus::Unknown) == 0);
    CHECK(std::string(transit::service_status_label(
              transit::ServiceStatus::InServicePattern)).find("servis desenine bağlı") !=
          std::string::npos);
    CHECK(std::string(transit::service_status_label(
              transit::ServiceStatus::NoServicePattern)).find("servis deseni yok") !=
          std::string::npos);
    // Hiçbir etiket "hizmette" veya "hizmet dışı" iddiasında bulunmaz.
    for (auto s : {transit::ServiceStatus::InServicePattern,
                   transit::ServiceStatus::NoServicePattern,
                   transit::ServiceStatus::Unknown}) {
        const std::string label = transit::service_status_label(s);
        CHECK(label.find("hizmet dışı") == std::string::npos);
        CHECK(label.find("hizmette") == std::string::npos);
    }

    // Desene bağlı her durağın en az bir modu vardır.
    int linked_without_mode = 0;
    for (const auto& s : net.stops) {
        if (s.service_status != transit::ServiceStatus::InServicePattern) continue;
        if (s.modes.empty()) ++linked_without_mode;
    }
    CHECK(linked_without_mode == 0);

    // Desene bağlı olmayan durak hiçbir hat/desende değildir ve rotalanamaz.
    std::map<std::string, int> unlinked_by_source;
    int unlinked_with_lines = 0;
    for (int i = 0; i < static_cast<int>(net.stops.size()); ++i) {
        const auto& s = net.stops[i];
        if (s.service_status != transit::ServiceStatus::NoServicePattern) continue;
        if (!s.lines.empty()) ++unlinked_with_lines;
        // modes alanı kaynak meta verisinden gelebilir; hizmet kanıtı DEĞİLDİR.
        // Rotalanabilirlik yalnız desen varlığına göre belirlenir.
        CHECK(!net.stop_routable(i));
        ++unlinked_by_source[s.source_id];
    }
    CHECK(unlinked_with_lines == 0);
    // Dağılım belgelenmiştir: 2024 GTFS'in kullanılmayan durakları + 2026
    // GeoJSON/GTFS kayıtları.
    CHECK(unlinked_by_source["public_transport_gtfs_2024"] == 6943);
    CHECK(unlinked_by_source["iett_stops_2026"] == 1073);
    CHECK(unlinked_by_source["iett_gtfs_2026"] == 276);

    // Desensiz hatlar da silinmez; yalnız rotalanabilir durak üretmezler.
    int lines_without_pattern = 0;
    std::set<int> lines_with_pattern;
    for (const auto& p : net.patterns) lines_with_pattern.insert(p.line);
    for (int i = 0; i < static_cast<int>(net.lines.size()); ++i) {
        if (lines_with_pattern.count(i)) continue;
        ++lines_without_pattern;
        const auto& l = net.lines[i];
        CHECK(l.source_id == "iett_gtfs_2026");
        CHECK((l.mode == "bus" || l.mode == "airport_bus" || l.mode == "metrobus"));
    }
    CHECK(lines_without_pattern == 299);
}

// ------------------------------------------------- 3. Hat kodu çakışmaları

TEST_CASE("Hat kodu çakışması kimliği bozmaz (kod + mod birlikte)") {
    const auto& net = N();
    REQUIRE(net.ready());

    std::map<std::string, std::set<std::string>> code_modes;
    for (const auto& l : net.lines) code_modes[l.code].insert(l.mode);
    std::set<std::string> collisions;
    for (const auto& [code, modes] : code_modes) {
        if (modes.size() > 1) collisions.insert(code);
    }
    // Altı kod farklı türlerde kullanılıyor; bunlar farklı hatlardır.
    CHECK(collisions == std::set<std::string>{"F1", "F2", "M5", "M7", "M8", "T2"});

    auto find_line = [&](const std::string& code, const std::string& mode) {
        for (int i = 0; i < static_cast<int>(net.lines.size()); ++i)
            if (net.lines[i].code == code && net.lines[i].mode == mode) return i;
        return -1;
    };

    int patternless_collision_lines = 0;
    for (const auto& code : collisions) {
        for (const auto& mode : code_modes[code]) {
            const int li = find_line(code, mode);
            REQUIRE(li >= 0);
            const auto stops = net.stops_on_line(li);
            if (stops.empty()) {
                // Desensiz hat: durak listesi yoktur, uydurulmaz.
                ++patternless_collision_lines;
                continue;
            }
            // Hattın ilk durağı, o durağın hat listesinde bu hatla birlikte.
            bool found = false;
            for (int s : net.lines_at_stop(stops.front())) found = found || s == li;
            CHECK(found);
            CHECK(net.stop_routable(stops.front()));
        }
    }
    CHECK(patternless_collision_lines == 4);  // F1/F2/M5/M7/M8 otobüs varyantlarının bir kısmı

    // T2: tramvay ile otobüs ayrı fiziksel duraklardan başlar; kimlik karışmaz.
    const int tram = find_line("T2", "tram");
    const int bus = find_line("T2", "bus");
    REQUIRE(tram >= 0);
    REQUIRE(bus >= 0);
    const auto tram_stops = net.stops_on_line(tram);
    const auto bus_stops = net.stops_on_line(bus);
    REQUIRE(!tram_stops.empty());
    REQUIRE(!bus_stops.empty());
    CHECK(net.lines[tram].id != net.lines[bus].id);
    CHECK(net.stops[tram_stops.front()].name == "Taksim");
    CHECK(net.stops[bus_stops.front()].name == "BEYOĞLU TÜNEL");
    // Durak kaydı yalnızca kendi hattını taşır.
    for (int s : net.lines_at_stop(tram_stops.front())) CHECK(s != bus);
    CHECK(net.stop_routable(tram_stops.front()));
    CHECK(net.stop_routable(bus_stops.front()));

    // Aynı kod + aynı tür mükerrer: yalnız ADA-EMN vapuru (belgelenmiş).
    std::map<std::pair<std::string, std::string>, int> cm;
    for (const auto& l : net.lines) ++cm[{l.code, l.mode}];
    int dup_code_mode = 0;
    for (const auto& [k, v] : cm) {
        if (v > 1) {
            ++dup_code_mode;
            CHECK(k.first == "ADA-EMN");
            CHECK(k.second == "ferry");
        }
    }
    CHECK(dup_code_mode == 1);
}

// ------------------------------------------------------ 4. Aktarma güveni

TEST_CASE("Aktarmalar kaynaklarına göre sınıflandırılır; mesafe tek başına kanıt değil") {
    const auto& net = N();
    REQUIRE(net.ready());

    CHECK(net.transfers.size() == 348);

    std::set<std::pair<int, int>> directed, unordered;
    std::map<transit::TransferConfidence, int> by_conf;
    std::map<transit::TransferSourceType, int> by_type;
    std::map<transit::TransferVerification, int> by_verification;
    int over_700 = 0, curated_over_700 = 0, max_curated_walk = 0;
    int zero_walk = 0, ratio_over_4 = 0, not_same_station_over_4 = 0;
    int duration_too_short = 0;

    for (const auto& t : net.transfers) {
        REQUIRE(t.from >= 0);
        REQUIRE(t.from < static_cast<int>(net.stops.size()));
        REQUIRE(t.to >= 0);
        REQUIRE(t.to < static_cast<int>(net.stops.size()));
        CHECK(t.from != t.to);
        CHECK(directed.insert({t.from, t.to}).second);   // yönlü mükerrer yok
        unordered.insert({std::min(t.from, t.to), std::max(t.from, t.to)});
        CHECK(t.walk_m >= 0);
        CHECK(t.walk_m <= 2300);                          // şehir içi yürüme sınırı
        CHECK(!t.source_url.empty());
        CHECK(t.verified);   // JSON alanı "rotada kullanılıyor" demek; doğruluk DEĞİL
        ++by_conf[t.confidence];
        ++by_type[t.source_type];
        ++by_verification[t.verification];
        // Kaynak türü, doğrulama durumu ve rota güveni tutarlı ama AYRI.
        if (t.source_type == transit::TransferSourceType::OfficialDataset) {
            CHECK(t.source_id == "rail_transfers_xlsx");
            CHECK(t.verification == transit::TransferVerification::SourceListed);
            CHECK(t.confidence == transit::TransferConfidence::OfficialDataset);
        } else if (t.source_type == transit::TransferSourceType::Curated) {
            CHECK(t.source_id == "curated_bus_rail");
            CHECK(t.verification == transit::TransferVerification::CuratedUnverified);
            CHECK(t.confidence == transit::TransferConfidence::CuratedMapping);
        } else {
            CHECK(t.verification == transit::TransferVerification::Unknown);
            CHECK(t.confidence == transit::TransferConfidence::Unknown);
        }
        // Hiçbir doğrulama durumu "bağımsız doğrulandı" demez.
        const std::string vlabel = transit::transfer_verification_label(t.verification);
        CHECK(vlabel.find("bağımsız doğrulanmadı") != std::string::npos);

        if (t.walk_m > 700) {
            ++over_700;
            if (t.confidence == transit::TransferConfidence::CuratedMapping) ++curated_over_700;
            CHECK(t.confidence != transit::TransferConfidence::Unknown);
        }
        if (t.confidence == transit::TransferConfidence::CuratedMapping)
            max_curated_walk = std::max(max_curated_walk, t.walk_m);
        if (t.walk_m == 0) ++zero_walk;

        // Mesafe–süre ilişkisi: süre, 1.2 m/s yürüme süresinden kısa olamaz.
        if (t.walk_m > 0 && t.duration_sec * 12 < t.walk_m * 10) ++duration_too_short;
        if (t.walk_m > 0 && t.duration_sec > 4 * t.walk_m / 1.2 &&
            t.duration_sec * 12 > 4 * t.walk_m * 10) {
            ++ratio_over_4;
            if (t.kind != "same_station") ++not_same_station_over_4;
        }
    }

    CHECK(unordered.size() == 174);                       // ters yön çiftleri
    CHECK(by_conf[transit::TransferConfidence::OfficialDataset] == 240);
    CHECK(by_conf[transit::TransferConfidence::CuratedMapping] == 108);
    CHECK(by_conf[transit::TransferConfidence::Unknown] == 0);
    CHECK(by_type[transit::TransferSourceType::OfficialDataset] == 240);
    CHECK(by_type[transit::TransferSourceType::Curated] == 108);
    CHECK(by_type[transit::TransferSourceType::Unknown] == 0);
    CHECK(by_verification[transit::TransferVerification::SourceListed] == 240);
    CHECK(by_verification[transit::TransferVerification::CuratedUnverified] == 108);
    CHECK(by_verification[transit::TransferVerification::Unknown] == 0);
    // Resmî veri seti kaydı ile bağımsız doğrulama ayrı kavramdır: hiçbir
    // kayıt "bağımsız doğrulanmış" durumunda değildir.
    CHECK(by_verification[transit::TransferVerification::SourceListed] !=
          by_verification[transit::TransferVerification::Unknown]);
    CHECK(over_700 == 36);                                // 32 resmî + 4 küratörlü
    CHECK(curated_over_700 == 4);
    CHECK(max_curated_walk == 786);                       // Bakırköy İDO ↔ Sahil
    CHECK(zero_walk == 4);                                // aynı istasyon içi
    CHECK(duration_too_short == 0);
    CHECK(ratio_over_4 == 14);                            // hepsi same_station
    CHECK(not_same_station_over_4 == 0);

    // Sınıf, source_id'den türetilir; JSON'daki verified alanından değil.
    for (const auto& t : net.transfers) {
        if (t.confidence == transit::TransferConfidence::OfficialDataset)
            CHECK(t.source_id == "rail_transfers_xlsx");
        else if (t.confidence == transit::TransferConfidence::CuratedMapping)
            CHECK(t.source_id == "curated_bus_rail");
    }
    // Küratörlü kayıt, "doğrulanmış aktarma" olarak sunulmaz.
    for (const auto& t : net.transfers) {
        if (t.verification != transit::TransferVerification::CuratedUnverified) continue;
        const std::string label = transit::transfer_confidence_label(t.confidence);
        CHECK(label.find("küratörlü") != std::string::npos);
        CHECK(label.find("bağımsız doğrulanmadı") != std::string::npos);
    }
}

// ------------------------------------------------------- 5. Geometri kalitesi

TEST_CASE("Geometri kalitesi sınıflandırılır; şematik/durak noktası ray diye sunulmaz") {
    const auto& net = N();
    REQUIRE(net.ready());

    CHECK(count_geometry(transit::GeometryQuality::Official) == 2868);
    CHECK(count_geometry(transit::GeometryQuality::Gtfs2024) == 135);
    CHECK(count_geometry(transit::GeometryQuality::StopPolyline) == 50);
    CHECK(count_geometry(transit::GeometryQuality::Schematic) == 6);
    CHECK(count_geometry(transit::GeometryQuality::None) == 0);

    // Şematik geometri yalnız küratörlü M11/T2/T6 hatlarında.
    std::set<std::string> schematic_lines;
    std::set<std::string> gtfs_modes;
    for (const auto& p : net.patterns) {
        if (p.geometry_quality == transit::GeometryQuality::Schematic)
            schematic_lines.insert(net.lines[p.line].code);
        if (p.geometry_quality == transit::GeometryQuality::Gtfs2024)
            gtfs_modes.insert(net.lines[p.line].mode);
    }
    CHECK(schematic_lines == std::set<std::string>{"M11", "T2", "T6"});
    CHECK(gtfs_modes == std::set<std::string>{"ferry", "marmaray", "funicular"});
}

// ---------------------------------------------------------- 6. Süre kalitesi

TEST_CASE("Süre kalitesi: 2024 verisi eski, sefersiz desenler ayrı sınıfta") {
    const auto& net = N();
    REQUIRE(net.ready());

    CHECK(count_time(transit::TimeQuality::Estimated) == 2903);
    CHECK(count_time(transit::TimeQuality::Gtfs2024Stale) == 148);
    CHECK(count_time(transit::TimeQuality::NoTrips) == 8);
    CHECK(count_time(transit::TimeQuality::Official) == 0);
    CHECK(count_time(transit::TimeQuality::Unknown) == 0);

    int trips_zero = 0, stale_without_2024_evidence = 0, notrips_with_trips = 0;
    for (const auto& p : net.patterns) {
        if (p.trips == 0) ++trips_zero;
        if (p.time_quality == transit::TimeQuality::Gtfs2024Stale) {
            const auto& d = net.lines[p.line].effective_date;
            const bool line_2024 = d.rfind("2024", 0) == 0;
            const bool basis_2024 = p.time_basis.find("gtfs_2024") != std::string::npos;
            if (!line_2024 && !basis_2024) ++stale_without_2024_evidence;
        }
        if (p.time_quality == transit::TimeQuality::NoTrips && p.trips != 0) ++notrips_with_trips;
        // Otobüs/metrobüs/havalimanı süreleri hiçbir zaman "resmî tarife" sayılmaz.
        if (net.lines[p.line].mode == "bus" || net.lines[p.line].mode == "metrobus" ||
            net.lines[p.line].mode == "airport_bus")
            CHECK(p.time_quality == transit::TimeQuality::Estimated);
    }
    CHECK(trips_zero == 32);
    CHECK(stale_without_2024_evidence == 0);
    CHECK(notrips_with_trips == 0);

    // 2024 GTFS İBB tarafından \"güncellenmeyecek\" olarak yayımlandı: 76 hat.
    int stale_lines = 0;
    for (const auto& l : net.lines)
        if (l.effective_date.rfind("2024", 0) == 0) ++stale_lines;
    CHECK(stale_lines == 76);

    // Geçerlilik penceresi anlık görüntü tarihiyle karşılaştırılır; yalnız
    // "2026" yılı güncellik kanıtı sayılmaz.
    int f_current = 0, f_stale = 0, f_future = 0, f_unknown = 0;
    for (const auto& l : net.lines) {
        switch (l.freshness) {
            case transit::FreshnessStatus::CurrentWindow: ++f_current; break;
            case transit::FreshnessStatus::Stale: ++f_stale; break;
            case transit::FreshnessStatus::Future: ++f_future; break;
            default: ++f_unknown; break;
        }
        if (l.effective_date.rfind("2024", 0) == 0)
            CHECK(l.freshness == transit::FreshnessStatus::Stale);
        if (l.source_id == "iett_gtfs_2026")
            CHECK(l.freshness == transit::FreshnessStatus::CurrentWindow);
    }
    CHECK(f_stale == 76);
    CHECK(f_current == 1116);
    CHECK(f_future == 0);
    CHECK(f_unknown == 0);
    // Etiket "hizmet aktif" iddiasında bulunmaz.
    const std::string fresh_label =
        transit::freshness_status_label(transit::FreshnessStatus::CurrentWindow);
    CHECK(fresh_label.find("aktiflik doğrulanmadı") != std::string::npos);
    CHECK(transit::classify_freshness("2026", "2026-12-07") ==
          transit::FreshnessStatus::Unknown);   // yalnız yıl → kanıt değil
    CHECK(transit::classify_freshness("2026-03-16/2026-12-31", "2026-12-07") ==
          transit::FreshnessStatus::CurrentWindow);
    CHECK(transit::classify_freshness("2024-12-31", "2026-12-07",
                                     "public_transport_gtfs_2024") ==
          transit::FreshnessStatus::Stale);
}

// -------------------------------------------------------- 7. Kaynak/lisans

TEST_CASE("Kaynak, lisans ve manifest gerçek durumu yansıtır") {
    const auto& net = N();
    REQUIRE(net.ready());

    const std::set<std::string> used_sources = {
        "curated_bus_rail", "curated_lines_2026", "iett_gtfs_2026", "iett_stops_2026",
        "metro_api_2026", "public_transport_gtfs_2024", "rail_transfers_xlsx"};
    std::set<std::string> seen;
    for (const auto& s : net.stops) seen.insert(s.source_id);
    for (const auto& l : net.lines) seen.insert(l.source_id);
    for (const auto& p : net.patterns) seen.insert(p.source_id);
    for (const auto& t : net.transfers) seen.insert(t.source_id);
    CHECK(seen == used_sources);

    std::ifstream f("data/network/manifest.json");
    REQUIRE(f.good());
    nlohmann::json m;
    f >> m;
    REQUIRE(m.contains("sources"));
    const auto& sources = m["sources"];
    CHECK(sources.size() == 7);

    int empty_license = 0;
    for (const auto& s : sources) {
        CHECK(s.contains("retrieved_at"));
        CHECK(!s["retrieved_at"].get<std::string>().empty());
        const std::string license = s.value("license", "");
        const std::string url = s.value("url", "");
        if (license.empty() || url.empty()) {
            ++empty_license;
            // Belgelenmiş eksik: küratörlü aktarma kaydı (Wikipedia, lisans yok).
            CHECK(s["name"] == "curated_bus_rail");
        }
    }
    CHECK(empty_license == 1);

    // Lisanslar kaynak bazında ayrı değerlendirilir; genel bir "verified"
    // damgası yoktur.
    std::map<std::string, nlohmann::json> by_name;
    for (const auto& s : sources) by_name[s.value("name", "")] = s;
    const auto license_of = [&](const std::string& name) {
        return by_name[name].value("license", "");
    };
    CHECK(license_of("İETT GTFS 2026").find("Açık Veri Lisansı") != std::string::npos);
    CHECK(license_of("İBB Public Transport GTFS 2024").find("Açık Veri Lisansı") !=
          std::string::npos);
    CHECK(license_of("Metro İstanbul GetStations 2026").find("Açık Veri Lisansı") !=
          std::string::npos);
    CHECK(license_of("Raylı Sistem Aktarma Bilgileri").find("Açık Veri Lisansı") !=
          std::string::npos);
    // OSM/ODbL ayrı ele alınır; küratörlü hat kaydı bunu açıkça yazar.
    CHECK(license_of("Küratörlü M11 / T2 / T6 hatları").find("ODbL") !=
          std::string::npos);
    CHECK(by_name["Küratörlü M11 / T2 / T6 hatları"].value("validation_status", "") ==
          "curated_station_list_and_coordinates");
    // Lisansı ve URL'si olmayan küratörlü aktarma kaydı UNKNOWN kalır;
    // lisans uydurulmaz.
    CHECK(license_of("curated_bus_rail").empty());
    CHECK(by_name["curated_bus_rail"].value("url", "").empty());
    for (const auto& [name, s] : by_name) {
        (void)name;
        const std::string l = s.value("license", "");
        CHECK(l.find("VERIFIED") == std::string::npos);
        CHECK(l.find("doğrulandı") == std::string::npos);
    }
    // Uygulamada görünen not, lisans ve atıf kaynaklarını ayırır.
    app::FullRouteProvider provider(net, "test");
    const std::string note = provider.data_note();
    CHECK(note.find("İBB Açık Veri") != std::string::npos);
    CHECK(note.find("ODbL") != std::string::npos);
    CHECK(note.find("CC BY 4.0") != std::string::npos);
    CHECK(note.find("curated_bus_rail") != std::string::npos);
    CHECK(note.find("21.04.2026") != std::string::npos);
    CHECK(note.find("güncellenmeyecek") != std::string::npos);

    // Manifest'teki dosya bütünlüğü beyanı gerçek dosyayla eşleşir.
    const auto size = std::filesystem::file_size("data/network/network.json");
    if (m.contains("network_bytes")) CHECK(m["network_bytes"].get<std::uintmax_t>() == size);
    const std::string declared = m.value("network_file", "");
    CHECK(declared.size() >= 12);
    CHECK(declared.rfind("network.json") != std::string::npos);
}

// ------------------------------------------------------------- 8. İlçe/konum

TEST_CASE("İlçe alanı uydurulmaz; koordinatlar İstanbul sınırında") {
    const auto& net = N();
    REQUIRE(net.ready());

    // Sınır verisi projede yok: ilçe alanı boş kalır, tahmin edilmez.
    int filled = 0;
    for (const auto& s : net.stops) filled += s.district.empty() ? 0 : 1;
    CHECK(filled == 0);

    for (const auto& s : net.stops) {
        CHECK(s.point.lat >= kIstanbulLatMin);
        CHECK(s.point.lat <= kIstanbulLatMax);
        CHECK(s.point.lon >= kIstanbulLonMin);
        CHECK(s.point.lon <= kIstanbulLonMax);
    }
}

// ------------------------------------------------ 9. Arama ve sağlayıcı

TEST_CASE("Arama desene bağlı durakları öne alır; desensiz seçim açıklanır") {
    const auto& net = N();
    REQUIRE(net.ready());
    app::FullRouteProvider provider(net, "test");

    // Sıralama değişmezi: desensiz kayıttan sonra desene bağlı kayıt gelmez.
    int checked = 0;
    for (int i = 0; i < static_cast<int>(net.stops.size()) && checked < 50; ++i) {
        if (net.stops[i].service_status != transit::ServiceStatus::NoServicePattern) continue;
        const auto hits = net.search(net.stops[i].name, 10);
        if (hits.empty()) continue;
        bool seen_unserved = false;
        for (const auto& h : hits) {
            if (!h.routable) seen_unserved = true;
            else CHECK_FALSE(seen_unserved);   // desene bağlı olan öne gelmeli
        }
        ++checked;
    }
    CHECK(checked > 0);

    // Sağlayıcı rotalanabilirlik bilgisini aynı şekilde taşır.
    for (const auto& h : provider.search("Esenler")) {
        CHECK(h.routable == net.stop_routable(h.place));
        CHECK(provider.routable_place(h.place) == h.routable);
    }

    // Desene bağlı olmayan bir durağa sahte rota uydurulmaz.
    int unserved = -1;
    for (int i = 0; i < static_cast<int>(net.stops.size()); ++i) {
        if (net.stops[i].service_status == transit::ServiceStatus::NoServicePattern) {
            unserved = i;
            break;
        }
    }
    REQUIRE(unserved >= 0);
    const app::PlaceInfo p = provider.place(unserved);
    CHECK_FALSE(p.routable);
    CHECK_FALSE(provider.routable_place(unserved));

    transit::RouteQuery q;
    const transit::RoutePlan plan = net.route(0, unserved, q);
    CHECK_FALSE(plan.found);
    CHECK(plan.legs.empty());
    CHECK(plan.error.find("servis deseni") != std::string::npos);
    CHECK(plan.error.find("hizmet dışı") == std::string::npos);
}

TEST_CASE("Raylı tarife 2024 GTFS'ten geldiği için eski etiketlenir ve gün bazlıdır") {
    const auto& net = N();
    REQUIRE(net.ready());

    int line = -1;
    for (std::size_t i = 0; i < net.lines.size(); ++i)
        if (net.lines[i].code == "M1A") line = static_cast<int>(i);
    REQUIRE(line >= 0);
    int pattern = -1;
    for (std::size_t i = 0; i < net.patterns.size() && pattern < 0; ++i) {
        const auto& p = net.patterns[i];
        if (p.line == line && p.trips > 0 &&
            p.time_basis == "public_transport_gtfs_2024_rail_schedule")
            pattern = static_cast<int>(i);
    }
    REQUIRE(pattern >= 0);
    const auto& p = net.patterns[pattern];

    CHECK(p.trips > 100);
    CHECK(p.time_quality == transit::TimeQuality::Gtfs2024Stale);
    CHECK(p.service_valid == false);
    CHECK(p.headway_basis == "weekday_service_2024");
    REQUIRE(p.service_start == "2019-05-06");
    CHECK(p.service_end == "2024-12-31");
    CHECK(p.first_dep >= 0);
    CHECK(p.last_dep > p.first_dep);
    // Hafta içi, cumartesi ve pazar sıklıkları manifestteki 2024 servis
    // takviminden türetilir; hafta sonu hafta içinden farklıdır.
    for (int d = 0; d < 7; ++d) CHECK(net.pattern_headway_on_day(pattern, d) > 0);
    CHECK(net.pattern_trips_on_day(pattern, 2) > 0);
    CHECK(net.pattern_trips_on_day(pattern, 5) != net.pattern_trips_on_day(pattern, 2));
    CHECK(net.pattern_active_on_date(pattern, "2024-12-09"));   // Pazartesi
    CHECK_FALSE(net.pattern_active_on_date(pattern, "2026-12-08"));

    int wait = -1;
    bool known = false, estimated = false;
    REQUIRE(net.pattern_wait_seconds(pattern, 0, p.first_dep / 60 + 1, "2024-12-09",
                                     wait, known, estimated));
    CHECK(wait >= 0);
    CHECK(estimated);
}

TEST_CASE("Sağlayıcı kalite notu gerçek sınıf sayılarını ve eksikleri yazar") {
    const auto& net = N();
    REQUIRE(net.ready());
    app::FullRouteProvider provider(net, "test");

    const std::string q = provider.quality_note();
    CHECK(!q.empty());
    CHECK(q.find("14445 servis desenine bağlı") != std::string::npos);
    CHECK(q.find("8292 servis deseni yok") != std::string::npos);
    CHECK(q.find("hizmet aktifliği doğrulanmadı") != std::string::npos);
    CHECK(q.find("hizmet dışı") == std::string::npos);
    CHECK(q.find("2868 kaynaklı") != std::string::npos);
    CHECK(q.find("135 GTFS-2024") != std::string::npos);
    CHECK(q.find("6 şematik") != std::string::npos);
    CHECK(q.find("2903 tahmini") != std::string::npos);
    CHECK(q.find("76 eski") != std::string::npos);
    CHECK(q.find("240 resmî veri seti kaydı (bağımsız doğrulanmadı)") != std::string::npos);
    CHECK(q.find("108 küratörlü (bağımsız doğrulanmadı)") != std::string::npos);
    CHECK(q.find("bağımsız doğrulanmadı") != std::string::npos);
    CHECK(q.find("aynı-durak-dizisi desen grubu (silinmedi)") != std::string::npos);
    CHECK(q.find("İlçe: kaynakta yok") != std::string::npos);
    CHECK(provider.scope_note().find("aktarma") != std::string::npos);
}

// ------------------------------------------- 10. Kaynak sınıflandırıcıları

TEST_CASE("Kaynağı bilinmeyen aktarma ve tarih UNKNOWN kalır") {
    CHECK(transit::classify_transfer_source("") == transit::TransferSourceType::Unknown);
    CHECK(transit::classify_transfer_verification("") ==
          transit::TransferVerification::Unknown);
    CHECK(transit::classify_transfer_confidence("gelecekteki_kaynak") ==
          transit::TransferConfidence::Unknown);
    CHECK(std::string(transit::transfer_confidence_label(
              transit::TransferConfidence::Unknown)) ==
          "kaynağı doğrulanmamış aktarma");
    CHECK(transit::classify_transfer_source("rail_transfers_xlsx") ==
          transit::TransferSourceType::OfficialDataset);
    CHECK(transit::classify_transfer_verification("rail_transfers_xlsx") ==
          transit::TransferVerification::SourceListed);
    CHECK(transit::classify_transfer_verification("curated_bus_rail") ==
          transit::TransferVerification::CuratedUnverified);
    CHECK(transit::classify_freshness("", "2026-12-07") ==
          transit::FreshnessStatus::Unknown);
}

TEST_CASE("Aynı durak dizisini paylaşan desenler alternatif rotada tekrarlanmaz") {
    const auto& net = N();
    REQUIRE(net.ready());

    // Aynı desen id'sini paylaşan vapur çiftinin uç durakları arasında rota
    // iste: dönen alternatiflerin hiçbiri aynı hat + durak dizisini tekrar
    // etmemeli (mükerrer kayıt ayrı rota gibi sunulmaz).
    std::map<std::string, std::vector<int>> by_id;
    for (int i = 0; i < static_cast<int>(net.patterns.size()); ++i)
        by_id[net.patterns[i].id].push_back(i);
    int ferry_checked = 0;
    for (const auto& [id, idxs] : by_id) {
        if (idxs.size() < 2) continue;
        const transit::Pattern& p = net.patterns[idxs.front()];
        REQUIRE(p.stops.size() >= 2);
        transit::RouteQuery q;
        q.mode = QueryMode::Fast;
        q.alternatives = 3;
        const auto plans = net.routes(p.stops.front(), p.stops.back(), q);
        std::set<std::string> signatures;
        for (const auto& plan : plans) {
            if (!plan.found) continue;
            std::string sig;
            for (const auto& leg : plan.legs) {
                if (leg.walk || leg.ride_segments == 0) continue;
                sig += "L" + std::to_string(leg.line) + ":";
                for (int si : leg.stops) sig += std::to_string(si) + ",";
                sig += ";";
            }
            if (!sig.empty()) CHECK(signatures.insert(sig).second);
        }
        ++ferry_checked;
    }
    CHECK(ferry_checked == 9);
}
