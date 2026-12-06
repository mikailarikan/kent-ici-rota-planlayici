// ============================================================================
// RotaİST — algo/dijkstra.hpp
// Durum grafında en kısa yol. Üç maliyet modeli tek kod tabanından:
//   Fast      : α·efektif_süre                (salt süre)
//   Balanced  : α·süre + β·aktarma + γ·yoğunluk
//   Comfort   : aynı formül, farklı katsayılar
//   Leksikografik (FewestTransfers ince ayarı): önce (aktarma), sonra (süre)
//
// TEMBEL SİLME: decrease-key yerine daha iyi maliyet bulunduğunda heap'e yeni
// kayıt eklenir; pop edilen kayıt bayatsa (d > dist[u]) atlanır. Elde yazılmış
// MinHeap'i sade tutar; karmaşıklık O((V+E) log V) olarak kalır.
//
// SEFERLİ MOD: maliyet sıralaması ile gerçek varış saati AYRI tutulur.
// Beklemeler binary search (next_departure) ile hesaplanır; FIFO özelliği
// (beklemek serbest) sayesinde zaman-bağımlı Dijkstra doğrudur.
// ============================================================================
#pragma once
#include "route.hpp"
#include "../model/network.hpp"

namespace rotaist {

struct CostModel {
    QueryMode mode = QueryMode::Fast;
    double alpha = 1.0, beta = 0.0, gamma = 0.0;
    bool timed = false;                 // sefer saatli mod
    int depart = 0;                     // hareket saati (dk)
    const ds::DynamicArray<double>* penalties = nullptr;  // alternatif ceza katsayıları
};

// Skaler maliyetli Dijkstra (Fast / Balanced / Comfort).
Route dijkstra(const Network& net, int from_stop, int to_stop, const CostModel& cm);

// Leksikografik Dijkstra: (aktarma sayısı, süre) — en az aktarma, sonra en hızlı.
Route dijkstra_lex(const Network& net, int from_stop, int to_stop);

} // namespace rotaist
