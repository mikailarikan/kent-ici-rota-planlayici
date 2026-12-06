// ============================================================================
// RotaİST — service/planner.hpp
// RoutePlanner: mod → algoritma yönlendirmesi + alternatif rota üretimi.
// CLI ve GUI aynı servisi çağırır (tek çekirdek, iki arayüz).
//
// ALTERNATİFLER (ceza yöntemi): en iyi rota bulunduktan sonra üzerindeki
// sürüş kenarlarının ARAMA maliyeti ×penalty yapılır ve yeniden aranır.
// Cezalar gerçek süreyi değiştirmez, yalnızca farklı koridorları teşvik eder.
// Aynı durak dizisine sahip rotalar elenir; sonuçlar quicksort ile sıralanır.
// ============================================================================
#pragma once
#include "../algo/route.hpp"
#include "../algo/dijkstra.hpp"
#include "../algo/bfs.hpp"
#include "../model/network.hpp"

namespace rotaist {

class RoutePlanner {
public:
    explicit RoutePlanner(const Network& net) : net_(net) {}

    // Metinle çözümleme (id veya ad) — bilinmeyen durakta UnknownStop döner.
    Route plan(const std::string& from, const std::string& to,
               QueryMode mode, int depart = -1) const;
    Route plan(int from_stop, int to_stop, QueryMode mode, int depart = -1) const;

    // En iyi rota + alternatifler (yalnızca skaler modlarda; BFS modlarında
    // tek sonuç döner çünkü ölçüt zaten tek optimumdur).
    ds::DynamicArray<Route> with_alternatives(int from_stop, int to_stop,
                                              QueryMode mode, int depart,
                                              int count) const;

    // En az aktarma sayısının BFS ile bağımsız doğrulaması (rapor/test için).
    TransferPlan transfer_plan(int from_stop, int to_stop) const {
        return bfs_line_graph(net_, from_stop, to_stop);
    }

private:
    CostModel cost_model(QueryMode mode, int depart) const;
    const Network& net_;
};

} // namespace rotaist
