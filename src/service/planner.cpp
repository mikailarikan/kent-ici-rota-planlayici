// ============================================================================
// RotaİST — service/planner.cpp
// ============================================================================
#include "planner.hpp"
#include "../ds/sorting.hpp"
#include "../ds/hash_map.hpp"
#include <sstream>

namespace rotaist {

CostModel RoutePlanner::cost_model(QueryMode mode, int depart) const {
    CostModel cm;
    cm.mode = mode;
    cm.timed = depart >= 0;
    cm.depart = depart;
    switch (mode) {
        case QueryMode::Fast:
            cm.alpha = 1; cm.beta = 0; cm.gamma = 0;
            break;
        case QueryMode::Balanced:
            cm.alpha = net_.config.balanced.time;
            cm.beta = net_.config.balanced.transfer;
            cm.gamma = net_.config.balanced.congestion;
            break;
        case QueryMode::Comfort:
            cm.alpha = net_.config.comfort.time;
            cm.beta = net_.config.comfort.transfer;
            cm.gamma = net_.config.comfort.congestion;
            break;
        default:
            break;
    }
    return cm;
}

Route RoutePlanner::plan(const std::string& from, const std::string& to,
                         QueryMode mode, int depart) const {
    int f = net_.resolve_stop(from), t = net_.resolve_stop(to);
    if (f < 0 || t < 0) {
        Route r;
        r.status = RouteStatus::UnknownStop;
        r.mode = mode;
        r.message = "Durak bulunamadı: ";
        if (f < 0) r.message += "'" + from + "' ";
        if (t < 0) r.message += "'" + to + "'";
        return r;
    }
    return plan(f, t, mode, depart);
}

Route RoutePlanner::plan(int from_stop, int to_stop, QueryMode mode, int depart) const {
    switch (mode) {
        case QueryMode::Fast:
        case QueryMode::Balanced:
        case QueryMode::Comfort:
            return dijkstra(net_, from_stop, to_stop, cost_model(mode, depart));
        case QueryMode::FewestTransfers: {
            // BFS hat grafı minimum aktarma sayısını verir; leksikografik
            // Dijkstra bu sayıyla en hızlı beton rotayı kurar.
            return dijkstra_lex(net_, from_stop, to_stop);
        }
        case QueryMode::FewestStops:
            return bfs_fewest_stops(net_, from_stop, to_stop);
        default:
            break;  // FewestWalking / FewestRides / Accessible: tam ağ profiline ait.
    }
    Route r; r.status = RouteStatus::UnknownStop; r.message = "Bu rota modu demo ağında desteklenmiyor.";
    return r;
}

// Rota imzası: durak dizisi (alternatif tekilleştirme).
static std::string route_signature(const Network& net, const Route& r) {
    std::ostringstream ss;
    int prev = -1;
    for (int s : r.state_path) {
        int stop = net.states[s].stop;
        if (stop != prev) { ss << stop << ","; prev = stop; }
    }
    return ss.str();
}

ds::DynamicArray<Route> RoutePlanner::with_alternatives(int from_stop, int to_stop,
                                                        QueryMode mode, int depart,
                                                        int count) const {
    ds::DynamicArray<Route> out;
    Route first = plan(from_stop, to_stop, mode, depart);
    out.push_back(first);
    if (first.status != RouteStatus::Ok || count <= 1) return out;
    if (mode == QueryMode::FewestTransfers || mode == QueryMode::FewestStops)
        return out;   // tek optimumlu ölçütler

    ds::DynamicArray<double> penalties(net_.rides.size(), 1.0);
    ds::HashMap<std::string, int, ds::StringHash> seen;
    seen.insert_or_assign(route_signature(net_, first), 1);

    int attempts = 0;
    while ((int)out.size() < count && attempts < count * 4) {
        ++attempts;
        // Önceki rotaların kenarlarını cezalandır → farklı koridor teşviki.
        for (const Route& r : out)
            for (int ride : r.ride_edges)
                penalties[ride] *= net_.config.alt_penalty;
        CostModel cm = cost_model(mode, depart);
        cm.penalties = &penalties;
        Route alt = dijkstra(net_, from_stop, to_stop, cm);
        if (alt.status != RouteStatus::Ok) break;
        std::string sig = route_signature(net_, alt);
        if (!seen.contains(sig)) {
            seen.insert_or_assign(sig, 1);
            out.push_back(alt);
        }
    }
    // Toplam süreye göre sırala (quicksort — gerçek kullanım).
    ds::quicksort(out, [](const Route& a, const Route& b) { return a.total_min < b.total_min; });
    return out;
}

} // namespace rotaist
