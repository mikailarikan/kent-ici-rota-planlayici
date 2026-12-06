// ============================================================================
// RotaİST — model/network.hpp
// Network: duraklar + hatlar + türetilmiş graflar + indeksler + yoğunluk durumu.
//
// İki graf birlikte yaşar:
//  1) Durum grafı (adj): (durak,hat) düğümleri — Dijkstra ve aktarma modellemesi.
//  2) Durak grafı (stop_adj): yalın durak düğümleri — en az durak BFS'i.
// Hat grafı (en az aktarma BFS'i) küçük olduğundan algo/bfs içinde kurulur.
//
// İndeksler (StopIndex): AVL (sıralı) + HashMap (O(1)) + Trie (öneri) +
// sıralı id dizisi (binary search). Dördü de gerçek sorgularda kullanılır.
// ============================================================================
#pragma once
#include "model.hpp"
#include "../ds/avl_tree.hpp"
#include "../ds/hash_map.hpp"
#include "../ds/trie.hpp"
#include "../ds/queue.hpp"
#include "../ds/binary_search.hpp"
#include "../ds/sorting.hpp"
#include "../core/types.hpp"

namespace rotaist {

struct StopNeighbor {
    int stop;       // komşu durak indeksi
    int ride;       // kullanılan sürüş kenarı indeksi
};

class Network {
public:
    // ---- Ham veri (yükleyici doldurur) ----
    ds::DynamicArray<Stop> stops;
    ds::DynamicArray<Line> lines;
    Config config;

    // ---- Türetilmiş graf ----
    ds::DynamicArray<RideEdge> rides;
    ds::DynamicArray<State> states;
    ds::DynamicArray<ds::DynamicArray<SEdge>> adj;          // durum grafı
    ds::DynamicArray<ds::DynamicArray<int>> line_state;     // hat -> pos -> durum id
    ds::DynamicArray<ds::DynamicArray<int>> stop_states;    // durak -> durum id listesi
    ds::DynamicArray<ds::DynamicArray<int>> stop_lines;     // durak -> hat indeksi listesi
    ds::DynamicArray<ds::DynamicArray<StopNeighbor>> stop_adj; // durak grafı
    ds::DynamicArray<ds::DynamicArray<double>> line_prefix; // hat içi prefix-sum (O(1) süre)
    ds::DynamicArray<ds::DynamicArray<int>> timetables;     // hat -> sıralı sefer dakikaları

    // ---- İndeksler ----
    ds::DynamicArray<int> sorted_ids;      // binary search için sıralı durak id'leri
    ds::DynamicArray<int> sorted_pos;      // sorted_ids[i] -> stops indeksi
    ds::AvlTree<std::string, int> name_avl;                 // katlanmış ad -> durak indeksi
    ds::HashMap<std::string, int, ds::StringHash> name_hash;
    ds::HashMap<std::string, int, ds::StringHash> line_hash;
    ds::Trie name_trie;

    // ---- Yoğunluk durumu ----
    int current_minutes = -1;               // -1 = statik (saat profili kapalı)
    ds::DynamicArray<int> line_congestion;  // hat override (-1 = otomatik)

    // Veri yüklendikten sonra türetilmiş yapıları kurar.
    void build();

    // ---- Aramalar ----
    int stop_index_by_id(int id) const;          // binary search O(log n)
    int stop_index_by_name(const std::string& name) const;  // hash O(1)
    int line_index(const std::string& id) const;
    int resolve_stop(const std::string& text) const;        // id veya ad

    // ---- Süre / yoğunluk ----
    int congestion_of_ride(int ride_id) const;
    double eff_time(int ride_id) const;
    double ride_time_between(int line, int pos_a, int pos_b) const;  // O(1) prefix-sum
    int next_departure(int line, int t) const;   // binary search; servis dışı → ertesi gün

    // ---- Düzenleme (NetworkEditor komutları bunları çağırır) ----
    void set_hour(int minutes) { current_minutes = minutes; }
    void set_ride_closed(int ride_id, bool closed) { rides[ride_id].closed = closed; }
    void set_ride_congestion(int ride_id, int c) { rides[ride_id].congestion_override = c; }
    void set_line_congestion(int line, int c) { line_congestion[line] = c; }

    // Belirli iki durak arasındaki sürüş kenarını bulur (yön fark etmez), yoksa -1.
    int find_ride(int line, int stop_a, int stop_b) const;

    // ---- Analiz ----
    int component_count() const;               // BFS ile bağlantılı bileşen sayısı
    std::size_t transfer_edge_count() const;
    bool is_split() const { return component_count() > 1; }

    // ---- İstatistik ----
    std::size_t state_count() const { return states.size(); }
    std::size_t ride_count() const { return rides.size(); }
};

} // namespace rotaist
