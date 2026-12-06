// ============================================================================
// RotaİST — algo/bfs.hpp
// BFS'in iki gerçek kullanımı (Queue = ds/queue.hpp halka tampon):
//
// 1) HAT GRAFINDA BFS → EN AZ AKTARMA SAYISI.
//    Düğüm = hat; iki hat ortak durak paylaşıyorsa kenar. Çok kaynaklı BFS
//    (kaynak durağı içeren hatlar) → hedef hatlara en kısa hat zinciri.
//    Aktarma sayısı = zincir uzunluğu - 1. Bu sayı, leksikografik Dijkstra'nın
//    sonucuyla çapraz doğrulanır (testlerde).
//
// 2) DURAK GRAFINDA BFS → EN AZ DURAK.
//    Ağırlıksız BFS minimum segment sayısını garanti eder; ardından hat
//    sürekliliği sezgisiyle bacaklar kurulur (durak sayısı değişmez).
// ============================================================================
#pragma once
#include "route.hpp"
#include "../model/network.hpp"

namespace rotaist {

struct TransferPlan {
    bool found = false;
    int transfers = 0;
    ds::DynamicArray<int> line_chain;    // hat indeksleri zinciri
    ds::DynamicArray<int> via_stops;     // zincirdeki geçiş durakları
};

TransferPlan bfs_line_graph(const Network& net, int from_stop, int to_stop);
Route bfs_fewest_stops(const Network& net, int from_stop, int to_stop);

} // namespace rotaist
