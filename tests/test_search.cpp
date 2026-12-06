// ============================================================================
// RotaİST — tests/test_search.cpp
// StopSearchService (ortak arama) + GuiState seçim senkronizasyonu testleri.
//
// Kapsam: Türkçe normalizasyon, noktalama toleransı, kelime ortası arama,
// ilçe/hat araması, bulanık eşleşme, aynı isimli duraklar, seçim durumu.
// ============================================================================
#define DOCTEST_CONFIG_IMPLEMENT_WITH_MAIN
#include "doctest.h"
#include "io/loader.hpp"
#include "service/search.hpp"
#include "gui/state.hpp"

using namespace rotaist;
using namespace rotaist::gui;

static Network demo() { return io::load_network("data"); }

static bool contains_stop(const ds::DynamicArray<SearchHit>& hits, const Network& net, const std::string& name) {
    for (const auto& h : hits)
        if (net.stops[h.stop].name == name) return true;
    return false;
}

// ---------------------------------------------------------------- normalizasyon
TEST_CASE("normalize_key: Türkçe katlama + noktalama + boşluk") {
    CHECK(normalize_key("Kadıköy") == "kadikoy");
    CHECK(normalize_key("KADIKÖY") == "kadikoy");
    CHECK(normalize_key("kadıköy") == "kadikoy");
    CHECK(normalize_key("Iğdır İSTANBUL") == "igdir istanbul");   // I->i, İ->i, ı->i
    CHECK(normalize_key("Laleli-İstanbul Üniversitesi") == "laleli istanbul universitesi");
    CHECK(normalize_key("  Şişli   Caddesi  ") == "sisli caddesi");
    CHECK(normalize_key("Emniyet-Fatih") == "emniyet fatih");
    CHECK(normalize_key("---") == "");
    CHECK(normalize_key("") == "");
}

TEST_CASE("edit_distance: Levenshtein + sınır") {
    CHECK(edit_distance("kadikoy", "kadikoy", 2) == 0);
    CHECK(edit_distance("kadikoi", "kadikoy", 2) == 1);
    CHECK(edit_distance("kadikoyy", "kadikoy", 2) == 1);
    CHECK(edit_distance("kadikoy", "karakoy", 2) == 2);
    CHECK(edit_distance("xyzqq", "kadikoy", 2) == -1);   // sınır aşımı
    CHECK(edit_distance("", "abc", 3) == 3);
    CHECK(edit_distance("abc", "", 2) == -1);
}

// ---------------------------------------------------------------- arama: ad
TEST_CASE("Arama: tam ad ve Türkçe varyantlar aynı durağı bulur") {
    Network net = demo();
    StopSearchService search(net);
    for (const char* q : {"Kadıköy", "kadıköy", "KADIKÖY", "kadikoy", "Kadıkoy", "KADIKOY"}) {
        auto r = search.resolve(q);
        REQUIRE(r.kind == ResolveKind::Exact);
        CHECK(net.stops[r.stop].name == "Kadıköy");
    }
    // id ile çözümleme korunur
    auto by_id = search.resolve("33");
    REQUIRE(by_id.kind == ResolveKind::Exact);
    CHECK(net.stops[by_id.stop].name == "Kadıköy");
}

TEST_CASE("Arama: noktalama/boşluk toleransı (Laleli-İstanbul Üniversitesi)") {
    Network net = demo();
    StopSearchService search(net);
    for (const char* q : {"Laleli-İstanbul Üniversitesi", "Laleli İstanbul Üniversitesi",
                          "laleli istanbul universitesi", "LALELİ-İSTANBUL ÜNİVERSİTESİ"}) {
        auto r = search.resolve(q);
        REQUIRE(r.kind == ResolveKind::Exact);
        CHECK(net.stops[r.stop].name == "Laleli-İstanbul Üniversitesi");
    }
}

TEST_CASE("Arama: kelime ortasından (token) arama") {
    Network net = demo();
    StopSearchService search(net);
    CHECK(contains_stop(search.search("istanbul"), net, "Laleli-İstanbul Üniversitesi"));
    CHECK(contains_stop(search.search("üniversitesi"), net, "Laleli-İstanbul Üniversitesi"));
    CHECK(contains_stop(search.search("universitesi"), net, "Laleli-İstanbul Üniversitesi"));
    CHECK(contains_stop(search.search("laleli"), net, "Laleli-İstanbul Üniversitesi"));
    CHECK(contains_stop(search.search("sabiha"), net, "Sabiha Gökçen Havalimanı"));
    CHECK(contains_stop(search.search("gökçen"), net, "Sabiha Gökçen Havalimanı"));
    CHECK(contains_stop(search.search("gokcen"), net, "Sabiha Gökçen Havalimanı"));
    // Çok kelimeli: iki kelime de eşleşmeli
    CHECK(contains_stop(search.search("laleli istanbul"), net, "Laleli-İstanbul Üniversitesi"));
}

TEST_CASE("Arama: Trie ad öneki hâlâ çalışır (mec -> Mecidiyeköy)") {
    Network net = demo();
    StopSearchService search(net);
    auto hits = search.search("mec");
    REQUIRE(!hits.empty());
    CHECK(net.stops[hits[0].stop].name == "Mecidiyeköy");
    CHECK(hits[0].kind == MatchKind::NamePrefix);
}

// ---------------------------------------------------------------- arama: ilçe/hat
TEST_CASE("Arama: ilçe adıyla ilgili duraklar") {
    Network net = demo();
    StopSearchService search(net);
    auto hits = search.search("Fatih");
    REQUIRE(hits.size() >= 5);
    for (const auto& h : hits) CHECK(net.stops[h.stop].district == "Fatih");
    // Emniyet-Fatih adında da "fatih" kelimesi var → en üstte olmalı
    CHECK(net.stops[hits[0].stop].name == "Emniyet-Fatih");
}

TEST_CASE("Arama: hat koduyla o hattın durakları") {
    Network net = demo();
    StopSearchService search(net);
    auto hits = search.search("M4");
    REQUIRE(hits.size() == 7);   // M4: 7 durak
    for (const auto& h : hits) {
        bool on_m4 = false;
        for (int li : net.stop_lines[h.stop])
            if (net.lines[li].id == "M4") on_m4 = true;
        CHECK(on_m4);
    }
    // Hat adı tokenı: Hacıosman M2 adındadır, Levent bu hattın durağıdır.
    auto by_line_name = search.search("haciosman", 46);
    CHECK(contains_stop(by_line_name, net, "Levent"));
    // Ulaşım türüyle arama
    auto ferry = search.search("vapur");
    REQUIRE(!ferry.empty());
    for (const auto& h : ferry) {
        bool is_ferry = false;
        for (int li : net.stop_lines[h.stop])
            if (net.lines[li].mode == "vapur") is_ferry = true;
        CHECK(is_ferry);
    }
}

// ---------------------------------------------------------------- arama: fuzzy
TEST_CASE("Arama: küçük yazım hataları mantıklı öneri üretir") {
    Network net = demo();
    StopSearchService search(net);
    CHECK(contains_stop(search.search("kadikoi"), net, "Kadıköy"));
    CHECK(contains_stop(search.search("kadikoyy"), net, "Kadıköy"));
    CHECK(contains_stop(search.search("leventt"), net, "Levent"));
    // Kısa sorguda tolerans dar: alakasız sonuç yok
    CHECK(search.search("xyzqq").empty());
    CHECK(search.resolve("xyzqq").kind == ResolveKind::NotFound);
}

TEST_CASE("Arama: tam eşleşme fuzzy'den önce gelir") {
    Network net = demo();
    StopSearchService search(net);
    auto hits = search.search("Kadıköy");
    REQUIRE(!hits.empty());
    CHECK(net.stops[hits[0].stop].name == "Kadıköy");
    CHECK(hits[0].kind == MatchKind::ExactName);
    CHECK(hits[0].score >= 1000);
}

// ---------------------------------------------------------------- arama: alias + aynı isim
TEST_CASE("Arama: alternatif adlar (alias)") {
    Network net = demo();
    StopSearchService search(net);
    auto r = search.resolve("Laleli");
    REQUIRE(r.kind == ResolveKind::Exact);
    CHECK(net.stops[r.stop].name == "Laleli-İstanbul Üniversitesi");
    auto itu = search.resolve("İTÜ");
    REQUIRE(itu.kind == ResolveKind::Exact);
    CHECK(net.stops[itu.stop].name == "İTÜ Ayazağa");
}

TEST_CASE("Arama: aynı isimli farklı duraklar birleştirilmez") {
    Network net;
    Stop a; a.id = 1; a.name = "Merkez"; a.district = "Merkez"; a.x = 0; a.y = 0;
    Stop b; b.id = 2; b.name = "Merkez"; b.district = "Merkez"; b.x = 50; b.y = 0;
    net.stops.push_back(a);
    net.stops.push_back(b);
    net.build();
    StopSearchService search(net);
    auto hits = search.search("merkez");
    CHECK(hits.size() == 2);                       // iki ayrı durak da listelenir
    CHECK(search.resolve("Merkez").kind == ResolveKind::Ambiguous);  // onaysız seçilmez
}

TEST_CASE("Arama: iki havalimanı 'Havalimanı' ile belirsizdir") {
    Network net = demo();
    StopSearchService search(net);
    auto r = search.resolve("Havalimanı");
    REQUIRE(r.kind == ResolveKind::Ambiguous);
    CHECK(r.hits.size() == 2);
    CHECK(contains_stop(r.hits, net, "Atatürk Havalimanı"));
    CHECK(contains_stop(r.hits, net, "Sabiha Gökçen Havalimanı"));
}

TEST_CASE("Arama: boş sorgu boş sonuç döner") {
    Network net = demo();
    StopSearchService search(net);
    CHECK(search.search("").empty());
    CHECK(search.search("   ").empty());
    CHECK(search.resolve("").kind == ResolveKind::NotFound);
}

// ---------------------------------------------------------------- seçim durumu
TEST_CASE("Seçim durumu: metin değişince seçim geçersiz olur") {
    GuiState st;
    st.select_origin(3, "Levent");
    CHECK(st.origin == 3);
    st.edit_origin_text("Leven");
    CHECK(st.origin == -1);                 // eski seçim temizlendi
    CHECK(st.from_text == "Leven");
}

TEST_CASE("Seçim durumu: bir alanın değişimi diğerini etkilemez") {
    GuiState st;
    st.select_origin(3, "Levent");
    st.select_dest(32, "Kadıköy");
    st.edit_dest_text("Kadık");
    CHECK(st.dest == -1);
    CHECK(st.origin == 3);                  // başlangıç korundu
    CHECK(st.to_text == "Kadık");
}

TEST_CASE("Seçim durumu: yer değiştirme metin+indeksi birlikte taşır") {
    GuiState st;
    st.select_origin(3, "Levent");
    st.select_dest(32, "Kadıköy");
    st.swap_selection();
    CHECK(st.origin == 32);
    CHECK(st.dest == 3);
    CHECK(st.from_text == "Kadıköy");
    CHECK(st.to_text == "Levent");
}

TEST_CASE("Seçim durumu: can_compute ve engel açıklamaları") {
    GuiState st;
    CHECK(!st.can_compute());                       // ikisi de yok
    st.select_origin(3, "Levent");
    CHECK(!st.can_compute());                       // varış yok
    CHECK(!st.compute_blocker().empty());
    st.select_dest(3, "Levent");                    // aynı durak
    CHECK(!st.can_compute());
    CHECK(st.compute_blocker().find("aynı") != std::string::npos);
    st.select_dest(32, "Kadıköy");
    CHECK(st.can_compute());
    CHECK(st.compute_blocker().empty());
}

TEST_CASE("Seçim durumu: seçim değişince eski sonuç bayat işaretlenir") {
    GuiState st;
    st.select_origin(3, "Levent");
    st.select_dest(32, "Kadıköy");
    st.has_result = true;
    st.result_stale = false;
    st.select_origin(4, "Taksim");                  // yeni seçim
    CHECK(st.result_stale);                         // eski rota güncel değil
    st.result_stale = false;
    st.edit_dest_text("Üsküdar");                   // yazarken de bayat
    CHECK(st.result_stale);
}
