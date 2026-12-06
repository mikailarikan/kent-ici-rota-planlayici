// ============================================================================
// RotaİST — service/bench.cpp
// ============================================================================
#include "bench.hpp"
#include "planner.hpp"
#include "../ds/avl_tree.hpp"
#include "../ds/min_heap.hpp"
#include "../ds/queue.hpp"
#include "../ds/stack.hpp"
#include "../ds/hash_map.hpp"
#include "../ds/sorting.hpp"
#include "../ds/binary_search.hpp"
#include <chrono>
#include <random>
#include <fstream>
#include <algorithm>
#include <cmath>

namespace rotaist::bench {

using Clock = std::chrono::steady_clock;

// Ölçüm döngülerinin derleyici tarafından ölü-kod eleme (DCE) ile silinmesini
// önler: birikim değeri volatile sink'e yazılır → gözlemlenebilir yan etki.
static volatile long long g_sink = 0;

template <class F>
static double time_ms(F&& f, int repeats = 5) {
    ds::DynamicArray<double> samples;
    for (int i = 0; i < repeats; ++i) {
        auto t0 = Clock::now();
        f();
        auto t1 = Clock::now();
        samples.push_back(std::chrono::duration<double, std::milli>(t1 - t0).count());
    }
    ds::quicksort(samples);
    return samples[samples.size() / 2];   // medyan
}

Network make_synthetic(int target) {
    Network net;
    int w = static_cast<int>(std::sqrt(static_cast<double>(target)));
    if (w < 2) w = 2;
    int h = (target + w - 1) / w;
    std::mt19937 rng(1234);
    // Izgara durakları
    for (int y = 0; y < h; ++y)
        for (int x = 0; x < w; ++x) {
            Stop s;
            s.id = y * w + x + 1;
            s.name = "S" + std::to_string(s.id);
            s.district = "B" + std::to_string(y);
            s.x = x * 10; s.y = y * 10;
            net.stops.push_back(std::move(s));
        }
    auto add_line = [&](const std::string& id, const ds::DynamicArray<int>& ids) {
        Line ln;
        ln.id = id; ln.name = id; ln.mode = "metro"; ln.color = "#3388ff";
        ln.headway = 5 + static_cast<int>(rng() % 6);
        ln.service_start = 360; ln.service_end = 1440;
        ln.congestion_sensitivity = 0.05;
        ln.stop_ids = ids;
        for (std::size_t i = 1; i < ids.size(); ++i)
            ln.seg_times.push_back(2.0 + static_cast<double>(rng() % 3));
        net.lines.push_back(std::move(ln));
    };
    for (int y = 0; y < h; ++y) {
        ds::DynamicArray<int> ids;
        for (int x = 0; x < w; ++x) ids.push_back(y * w + x + 1);
        add_line("R" + std::to_string(y), ids);
    }
    for (int x = 0; x < w; ++x) {
        ds::DynamicArray<int> ids;
        for (int y = 0; y < h; ++y) ids.push_back(y * w + x + 1);
        add_line("C" + std::to_string(x), ids);
    }
    net.config.transfer_walk = 5;
    net.build();
    return net;
}

static Row row(const std::string& name, const std::string& size, double ms, const std::string& note = "") {
    Row r; r.name = name; r.size = size; r.ms = ms; r.note = note;
    return r;
}

ds::DynamicArray<Row> quick(const Network& net) {
    ds::DynamicArray<Row> rows;
    RoutePlanner pl(net);
    std::mt19937 rng(7);
    // Demo ağ: 500 rastgele sorgu
    double ms = time_ms([&]() {
        for (int i = 0; i < 500; ++i) {
            int a = rng() % net.stops.size(), b = rng() % net.stops.size();
            auto r = pl.plan(a, b, QueryMode::Fast);
            (void)r;
        }
    }, 5);
    rows.push_back(row("Dijkstra (demo ağ)", "500 sorgu", ms, "toplam; sorgu başına " + std::to_string(ms / 500 * 1000) + " µs"));
    // Sıralamalar 100k
    std::mt19937 rng2(99);
    ds::DynamicArray<int> base;
    for (int i = 0; i < 100000; ++i) base.push_back(static_cast<int>(rng2()));
    ds::DynamicArray<int> a = base;
    rows.push_back(row("Quicksort", "100000", time_ms([&]() { a = base; ds::quicksort(a); }, 3)));
    a = base;
    rows.push_back(row("Mergesort", "100000", time_ms([&]() { a = base; ds::mergesort(a); }, 3)));
    a = base;
    rows.push_back(row("Heapsort", "100000", time_ms([&]() { a = base; ds::heapsort(a); }, 3)));
    return rows;
}

ds::DynamicArray<Row> full(const Network& net) {
    ds::DynamicArray<Row> rows = quick(net);
    std::mt19937 rng(42);

    // AVL: 100k ekle + 100k bul
    rows.push_back(row("AVL insert", "100000", time_ms([&]() {
        ds::AvlTree<int, int> t;
        for (int i = 0; i < 100000; ++i) t.insert(static_cast<int>(rng()), i);
    }, 3)));
    {
        ds::AvlTree<int, int> t;
        for (int i = 0; i < 100000; ++i) t.insert(i, i);
        rows.push_back(row("AVL find", "100000", time_ms([&]() {
            long long acc = 0;
            for (int i = 0; i < 100000; ++i) { auto* p = t.find(i); if (p) acc += *p; }
            g_sink = acc;
        }, 3)));
    }
    // MinHeap: 100k push + pop
    rows.push_back(row("MinHeap push+pop", "100000", time_ms([&]() {
        ds::MinHeap<int> h;
        for (int i = 0; i < 100000; ++i) h.push(static_cast<int>(rng()));
        while (!h.empty()) h.pop();
    }, 3)));
    // Queue / Stack
    rows.push_back(row("Queue enq+deq", "200000", time_ms([&]() {
        ds::Queue<int> q;
        for (int i = 0; i < 200000; ++i) q.enqueue(i);
        while (!q.empty()) q.dequeue();
    }, 3)));
    rows.push_back(row("Stack push+pop", "200000", time_ms([&]() {
        ds::Stack<int> s;
        for (int i = 0; i < 200000; ++i) s.push(i);
        while (!s.empty()) s.pop();
    }, 3)));
    // HashMap
    rows.push_back(row("HashMap insert+find", "100000", time_ms([&]() {
        ds::HashMap<std::string, int, ds::StringHash> m;
        for (int i = 0; i < 100000; ++i) m.insert_or_assign("anahtar" + std::to_string(i), i);
        long long acc = 0;
        for (int i = 0; i < 100000; ++i) { auto* p = m.find("anahtar" + std::to_string(i)); if (p) acc += *p; }
        g_sink = acc;
    }, 3)));
    // Binary search
    {
        ds::DynamicArray<int> sorted;
        for (int i = 0; i < 100000; ++i) sorted.push_back(i * 2);
        rows.push_back(row("Binary search", "100000", time_ms([&]() {
            long long acc = 0;
            for (int i = 0; i < 100000; ++i) acc += static_cast<long long>(ds::lower_bound(sorted, i));
            g_sink = acc;
        }, 3)));
    }
    // Sentetik ağlar
    for (int target : {1000, 10000}) {
        Network syn = make_synthetic(target);
        RoutePlanner pl(syn);
        std::mt19937 r2(5);
        int queries = 100;
        double ms = time_ms([&]() {
            for (int i = 0; i < queries; ++i) {
                int a = r2() % syn.stops.size(), b = r2() % syn.stops.size();
                auto rt = pl.plan(a, b, QueryMode::Fast);
                (void)rt;
            }
        }, 3);
        rows.push_back(row("Dijkstra (sentetik)", std::to_string(syn.stops.size()) + " durak / " +
                           std::to_string(syn.states.size()) + " durum", ms,
                           std::to_string(queries) + " sorgu; sorgu başına " + std::to_string(ms / queries) + " ms"));
    }
    return rows;
}

void write_csv(const std::string& path, const ds::DynamicArray<Row>& rows) {
    std::ofstream f(path);
    if (!f) throw std::runtime_error("Dosya yazılamadı: " + path);
    f << "operation,size,median_ms,note\n";
    for (const Row& r : rows)
        f << "\"" << r.name << "\",\"" << r.size << "\"," << r.ms << ",\"" << r.note << "\"\n";
}

void write_markdown(const std::string& path, const ds::DynamicArray<Row>& rows) {
    std::ofstream f(path);
    if (!f) throw std::runtime_error("Dosya yazılamadı: " + path);
    f << "| Operasyon | Boyut | Medyan (ms) | Not |\n|---|---|---|---|\n";
    for (const Row& r : rows)
        f << "| " << r.name << " | " << r.size << " | " << r.ms << " | " << r.note << " |\n";
}

} // namespace rotaist::bench
