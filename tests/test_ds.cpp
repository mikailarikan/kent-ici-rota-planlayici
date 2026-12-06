// ============================================================================
// RotaİST — tests/test_ds.cpp
// Faz 1: Veri yapıları kütüphanesi birim testleri (doctest).
// std::map / std::sort / std::priority_queue yalnızca TEST ORAKLESİ olarak
// kullanılır — çekirdek kodda hazır container yoktur.
// ============================================================================
#define DOCTEST_CONFIG_IMPLEMENT_WITH_MAIN
#include "doctest.h"

#include "ds/dynamic_array.hpp"
#include "ds/stack.hpp"
#include "ds/queue.hpp"
#include "ds/min_heap.hpp"
#include "ds/avl_tree.hpp"
#include "ds/hash_map.hpp"
#include "ds/trie.hpp"
#include "ds/sorting.hpp"
#include "ds/binary_search.hpp"
#include "core/types.hpp"

#include <map>
#include <queue>
#include <random>
#include <algorithm>
#include <string>
#include <vector>

using namespace rotaist;
using namespace rotaist::ds;

// ---------------------------------------------------------------- DynamicArray
TEST_CASE("DynamicArray: temel işlemler ve büyüme") {
    DynamicArray<int> a;
    for (int i = 0; i < 1000; ++i) a.push_back(i);
    REQUIRE(a.size() == 1000);
    REQUIRE(a.capacity() >= 1000);
    REQUIRE(a[0] == 0);
    REQUIRE(a[999] == 999);
    a.pop_back();
    REQUIRE(a.back() == 998);
    a[5] = 42;
    REQUIRE(a[5] == 42);
    CHECK_THROWS_AS(a[1000], std::out_of_range);
    a.resize(3);
    REQUIRE(a.size() == 3);
}

TEST_CASE("DynamicArray: kopya/taşıma derinliği (string ile)") {
    DynamicArray<std::string> a;
    a.push_back("rota"); a.push_back("istanbul");
    DynamicArray<std::string> b = a;
    b[0] = "degisti";
    REQUIRE(a[0] == "rota");           // derin kopya: a etkilenmedi
    DynamicArray<std::string> c = std::move(b);
    REQUIRE(c.size() == 2);
    REQUIRE(c[1] == "istanbul");
}

// ----------------------------------------------------------------------- Stack
TEST_CASE("Stack: LIFO + underflow") {
    Stack<int> s;
    CHECK_THROWS_AS(s.pop(), std::underflow_error);
    CHECK_THROWS_AS(s.top(), std::underflow_error);
    for (int i = 0; i < 100; ++i) s.push(i);
    for (int i = 99; i >= 0; --i) REQUIRE(s.pop() == i);
    CHECK(s.empty());
}

TEST_CASE("Stack: undo/redo senaryosu (gerçek kullanım)") {
    // Durum: kapalı segment sayısı. Komutlar: +1 / -1.
    Stack<int> undo, redo;
    int state = 0;
    auto apply = [&](int delta) { state += delta; undo.push(delta); while (!redo.empty()) redo.pop(); };
    auto do_undo = [&]() { int d = undo.pop(); state -= d; redo.push(d); };
    auto do_redo = [&]() { int d = redo.pop(); state += d; undo.push(d); };
    apply(1); apply(1); apply(1);
    REQUIRE(state == 3);
    do_undo(); do_undo();
    REQUIRE(state == 1);
    do_redo();
    REQUIRE(state == 2);
    apply(1);                          // yeni komut redo geçmişini siler
    CHECK(redo.empty());
    do_undo();
    REQUIRE(state == 2);
}

// ----------------------------------------------------------------------- Queue
TEST_CASE("Queue: FIFO + halka taşması + büyüme") {
    Queue<int> q;
    CHECK_THROWS_AS(q.dequeue(), std::underflow_error);
    // Halkayı defalarca sar: enqueue/dequeue dönüşümlü
    int next = 0, expected = 0;
    for (int round = 0; round < 50; ++round) {
        for (int i = 0; i < 13; ++i) q.enqueue(next++);
        for (int i = 0; i < 13; ++i) REQUIRE(q.dequeue() == expected++);
        CHECK(q.empty());
    }
    // Büyüme: 1000 eleman
    for (int i = 0; i < 1000; ++i) q.enqueue(i);
    REQUIRE(q.size() == 1000);
    for (int i = 0; i < 1000; ++i) REQUIRE(q.dequeue() == i);
}

TEST_CASE("Queue: kopya semantiği") {
    Queue<std::string> q;
    q.enqueue("a"); q.enqueue("b");
    Queue<std::string> r = q;
    REQUIRE(r.dequeue() == "a");
    REQUIRE(q.dequeue() == "a");       // bağımsız kopya
    REQUIRE(q.dequeue() == "b");
}

// --------------------------------------------------------------------- MinHeap
TEST_CASE("MinHeap: rastgele işlemler std::priority_queue oraklesiyle") {
    std::mt19937 rng(42);
    MinHeap<int> h;
    std::priority_queue<int, std::vector<int>, std::greater<int>> oracle;
    for (int i = 0; i < 20000; ++i) {
        int op = rng() % 3;
        if (op < 2 || oracle.empty()) {
            int v = static_cast<int>(rng() % 100000);
            h.push(v); oracle.push(v);
        } else {
            REQUIRE(h.pop() == oracle.top());
            oracle.pop();
        }
        if (i % 500 == 0) REQUIRE(h.verify());
        REQUIRE(h.size() == oracle.size());
    }
    while (!oracle.empty()) { REQUIRE(h.pop() == oracle.top()); oracle.pop(); }
}

TEST_CASE("MinHeap: Floyd build O(n) + özel karşılaştırıcı (Dijkstra kaydı)") {
    DynamicArray<int> items{9, 4, 7, 1, 8, 2, 6, 3, 5, 0};
    MinHeap<int> h(items);
    REQUIRE(h.verify());
    for (int i = 0; i < 10; ++i) REQUIRE(h.pop() == i);

    using Rec = std::pair<double, int>;   // (maliyet, düğüm)
    MinHeap<Rec> pq;
    pq.push({5.0, 1}); pq.push({2.5, 2}); pq.push({2.5, 0});
    auto r = pq.pop();
    REQUIRE(r.first == 2.5);
    REQUIRE(r.second == 0);               // eşit maliyette küçük indeks önce
}

// ------------------------------------------------------------------------- AVL
TEST_CASE("AVL: dört rotasyon tipi") {
    { AvlTree<int,int> t; t.insert(3,0); t.insert(2,0); t.insert(1,0);   // LL
      REQUIRE(t.height() == 2); REQUIRE(t.verify()); }
    { AvlTree<int,int> t; t.insert(1,0); t.insert(2,0); t.insert(3,0);   // RR
      REQUIRE(t.height() == 2); REQUIRE(t.verify()); }
    { AvlTree<int,int> t; t.insert(3,0); t.insert(1,0); t.insert(2,0);   // LR
      REQUIRE(t.height() == 2); REQUIRE(t.verify()); }
    { AvlTree<int,int> t; t.insert(1,0); t.insert(3,0); t.insert(2,0);   // RL
      REQUIRE(t.height() == 2); REQUIRE(t.verify()); }
}

TEST_CASE("AVL: 8000 rastgele işlem std::map oraklesiyle + invazyant") {
    std::mt19937 rng(7);
    AvlTree<int, int> t;
    std::map<int, int> oracle;
    for (int i = 0; i < 8000; ++i) {
        int k = static_cast<int>(rng() % 2000);
        int op = rng() % 3;
        if (op < 2) {
            bool added = t.insert(k, i);
            REQUIRE(added == (oracle.count(k) == 0));
            oracle[k] = i;
        } else {
            bool removed = t.remove(k);
            REQUIRE(removed == (oracle.count(k) > 0));
            oracle.erase(k);
        }
        REQUIRE(t.size() == oracle.size());
        if (i % 200 == 0) REQUIRE(t.verify());
    }
    // in_order == sıralı anahtarlar
    std::vector<int> keys;
    t.in_order([&](const int& k, const int&) { keys.push_back(k); });
    REQUIRE(std::is_sorted(keys.begin(), keys.end()));
    REQUIRE(keys.size() == oracle.size());
    for (auto& kv : oracle) REQUIRE(*t.find(kv.first) == kv.second);
}

TEST_CASE("AVL: aralık sorgusu + string anahtar (durak indeksi senaryosu)") {
    AvlTree<std::string, int> t;
    const char* names[] = {"levent","gayrettepe","taksim","yenikapı","aksaray","kadıköy","mecidiyeköy","üsküdar"};
    for (int i = 0; i < 8; ++i) t.insert(names[i], i);
    std::vector<std::string> got;
    t.range("a", "m", [&](const std::string& k, const int&) { got.push_back(k); });
    for (auto& k : got) { REQUIRE(k >= "a"); REQUIRE(k <= "m"); }
    REQUIRE(std::is_sorted(got.begin(), got.end()));
    REQUIRE(t.contains("levent"));
    REQUIRE_FALSE(t.contains("yokboyle"));
    AvlTree<std::string,int> c = t;      // derin kopya
    REQUIRE(c.remove("levent"));
    REQUIRE(t.contains("levent"));
}

// -------------------------------------------------------------------- HashMap
TEST_CASE("HashMap: 3000 işlem + rehash + oracle") {
    std::mt19937 rng(99);
    HashMap<std::string, int, StringHash> m;
    std::map<std::string, int> oracle;
    for (int i = 0; i < 3000; ++i) {
        std::string k = "durak" + std::to_string(rng() % 800);
        int op = rng() % 4;
        if (op < 3) { m.insert_or_assign(k, i); oracle[k] = i; }
        else { REQUIRE(m.remove(k) == (oracle.count(k) > 0)); oracle.erase(k); }
        REQUIRE(m.size() == oracle.size());
    }
    REQUIRE(m.bucket_count() > 16);      // rehash gerçekleşti
    for (auto& kv : oracle) REQUIRE(*m.find(kv.first) == kv.second);
    REQUIRE(m.find("yok") == nullptr);
}

// ----------------------------------------------------------------------- Trie
TEST_CASE("Trie: ekleme, bulma, öneri + popülerlik") {
    Trie tr;
    tr.insert("Mecidiyeköy", 0);
    tr.insert("Merter", 1);
    tr.insert("Marmaray", 2);
    tr.insert("Levent", 3);
    REQUIRE(tr.find("mecidiyekoy") == 0);
    REQUIRE(tr.find("MECİDİYEKÖY") == 0);      // katlama
    REQUIRE(tr.find("Laleli-İstanbul") == -1);
    auto sug = tr.suggestions("me", 5);
    REQUIRE(sug.size() == 2);            // "marmaray" 'ma' ile başlar, 'me' değil
    tr.record_usage("Merter"); tr.record_usage("Merter");
    sug = tr.suggestions("me", 5);
    REQUIRE(sug[0].value == 1);                 // popüler olan öne geçti
    sug = tr.suggestions("lev", 5);
    REQUIRE(sug.size() == 1);
    REQUIRE(sug[0].value == 3);
}

// ------------------------------------------------------------------ Sıralamalar
static void check_sort(void (*fn)(DynamicArray<int>&), unsigned seed) {
    std::mt19937 rng(seed);
    for (int trial = 0; trial < 30; ++trial) {
        int n = static_cast<int>(rng() % 3000);
        DynamicArray<int> a;
        std::vector<int> oracle;
        for (int i = 0; i < n; ++i) { int v = static_cast<int>(rng() % 500); a.push_back(v); oracle.push_back(v); }
        fn(a);
        std::sort(oracle.begin(), oracle.end());
        REQUIRE(a.size() == oracle.size());
        for (int i = 0; i < n; ++i) REQUIRE(a[i] == oracle[i]);
    }
}
TEST_CASE("Quicksort: rastgele + oracle") { check_sort([](DynamicArray<int>& a){ quicksort(a); }, 1); }
TEST_CASE("Mergesort: rastgele + oracle") { check_sort([](DynamicArray<int>& a){ mergesort(a); }, 2); }
TEST_CASE("Heapsort: rastgele + oracle")   { check_sort([](DynamicArray<int>& a){ heapsort(a); }, 3); }

TEST_CASE("Sıralamalar: kenar durumlar (boş, tek, eşit, ters, sıralı)") {
    auto wrap = [](auto alg) {
        DynamicArray<int> e; alg(e); REQUIRE(e.empty());
        DynamicArray<int> one{5}; alg(one); REQUIRE(one[0] == 5);
        DynamicArray<int> eq(500, 7); alg(eq); for (int v : eq) REQUIRE(v == 7);
        DynamicArray<int> rev, asc;
        for (int i = 1000; i > 0; --i) rev.push_back(i);
        for (int i = 0; i < 1000; ++i) asc.push_back(i);
        alg(rev); alg(asc);
        for (int i = 0; i < 1000; ++i) { REQUIRE(rev[i] == i + 1); REQUIRE(asc[i] == i); }
    };
    wrap([](DynamicArray<int>& a){ quicksort(a); });
    wrap([](DynamicArray<int>& a){ mergesort(a); });
    wrap([](DynamicArray<int>& a){ heapsort(a); });
}

TEST_CASE("Mergesort KARARLILIĞI: eşit anahtarlarda göreli sıra korunur") {
    struct Rec { int key; int seq; };
    DynamicArray<Rec> a;
    for (int i = 0; i < 1000; ++i) a.push_back({i % 7, i});
    mergesort(a, [](const Rec& x, const Rec& y){ return x.key < y.key; });
    for (std::size_t i = 1; i < a.size(); ++i) {
        REQUIRE(a[i-1].key <= a[i].key);
        if (a[i-1].key == a[i].key) REQUIRE(a[i-1].seq < a[i].seq);
    }
}

TEST_CASE("Quicksort: 100k eşit eleman (pivot tuzağı) stack taşmasın") {
    DynamicArray<int> a(100000, 42);
    quicksort(a);
    REQUIRE(a.size() == 100000);
}

// --------------------------------------------------------------- Binary search
TEST_CASE("Binary search: sınırlar, duplicate, boş dizi") {
    DynamicArray<int> a{2, 4, 4, 4, 6, 8};
    REQUIRE(lower_bound(a, 4) == 1);
    REQUIRE(upper_bound(a, 4) == 4);
    REQUIRE(lower_bound(a, 1) == 0);
    REQUIRE(lower_bound(a, 9) == 6);
    REQUIRE(find_index(a, 6) == 4);
    REQUIRE(find_index(a, 5) == -1);
    DynamicArray<int> e;
    REQUIRE(lower_bound(e, 1) == 0);
    REQUIRE(find_index(e, 1) == -1);
    DynamicArray<int> one{7};
    REQUIRE(find_index(one, 7) == 0);
    REQUIRE(lower_bound(one, 8) == 1);
}

TEST_CASE("Binary search: sefer saati senaryosu (gerçek kullanım)") {
    // M2: 06:00'dan itibaren 6 dk'da bir → 360, 366, 372, ...
    DynamicArray<int> dep;
    for (int t = 360; t <= 1440; t += 6) dep.push_back(t);
    int arrive = 8 * 60 + 15;                        // 08:15
    std::size_t i = lower_bound(dep, arrive);
    REQUIRE(dep[i] == 8 * 60 + 18);                  // 08:18
    REQUIRE(dep[lower_bound(dep, 360)] == 360);      // tam eşleşme
    REQUIRE(lower_bound(dep, 1441) == dep.size());   // servis sonu → ertesi gün
}

// ------------------------------------------------------------------ Yardımcılar
TEST_CASE("Türkçe katlama") {
    REQUIRE(fold_tr("İTÜ Ayazağa") == "itu ayazaga");
    REQUIRE(fold_tr("Şişli-Mecidiyeköy") == "sisli-mecidiyekoy");
    REQUIRE(fold_tr("ĞÜZERGÂH Çeşme ıİ") == "guzergah cesme ii");
    REQUIRE(fold_tr("Sabiha Gökçen") == "sabiha gokcen");
}

TEST_CASE("Saat dönüşümleri") {
    REQUIRE(parse_hhmm("08:15") == 495);
    REQUIRE(parse_hhmm("24:00") == 1440);
    CHECK_THROWS(parse_hhmm("25:00"));
    CHECK_THROWS(parse_hhmm("abc"));
    REQUIRE(fmt_hhmm(495) == "08:15");
    REQUIRE(fmt_hhmm(1440 + 360) == "ertesi gün 06:00");
}

TEST_CASE("Mod ayrıştırma") {
    REQUIRE(parse_mode("fast") == QueryMode::Fast);
    REQUIRE(parse_mode("hızlı") == QueryMode::Fast);
    REQUIRE(parse_mode("fewest_transfers") == QueryMode::FewestTransfers);
    REQUIRE(parse_mode("az_aktarma") == QueryMode::FewestTransfers);
    CHECK_THROWS(parse_mode("uçak"));
}
