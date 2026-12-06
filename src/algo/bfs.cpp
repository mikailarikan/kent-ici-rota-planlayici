// ============================================================================
// RotaİST — algo/bfs.cpp
// ============================================================================
#include "bfs.hpp"
#include "../ds/queue.hpp"
#include "../ds/stack.hpp"

namespace rotaist {

// ---------------------------------------------------------------------------
// 1) Hat grafında BFS — en az aktarma sayısı + hat zinciri
// ---------------------------------------------------------------------------
TransferPlan bfs_line_graph(const Network& net, int from_stop, int to_stop) {
    TransferPlan plan;
    if (from_stop < 0 || to_stop < 0) return plan;
    if (from_stop == to_stop) { plan.found = true; plan.transfers = 0; return plan; }

    const std::size_t nl = net.lines.size();
    // Hat grafı adjacency: ortak durak üzerinden klikler
    ds::DynamicArray<ds::DynamicArray<int>> ladj(nl);
    for (std::size_t s = 0; s < net.stops.size(); ++s) {
        const auto& ls = net.stop_lines[s];
        for (std::size_t i = 0; i < ls.size(); ++i)
            for (std::size_t j = i + 1; j < ls.size(); ++j) {
                ladj[ls[i]].push_back(ls[j]);
                ladj[ls[j]].push_back(ls[i]);
            }
    }
    // Kapalı hatları ele: tüm segmentleri kapalıysa hat kullanılamaz sayılır.
    ds::DynamicArray<bool> line_dead(nl, false);
    for (std::size_t l = 0; l < nl; ++l) {
        bool any_open = false;
        for (const RideEdge& re : net.rides)
            if (re.line == (int)l && !re.closed) { any_open = true; break; }
        line_dead[l] = !any_open;
    }

    ds::DynamicArray<int> dist(nl, -1);
    ds::DynamicArray<int> parent(nl, -1);
    ds::Queue<int> q;
    for (int l : net.stop_lines[from_stop]) {
        if (line_dead[l]) continue;
        dist[l] = 0;
        q.enqueue(l);
    }
    int target = -1;
    while (!q.empty()) {
        int u = q.dequeue();
        bool is_target = false;
        for (int l : net.stop_lines[to_stop]) if (l == u) { is_target = true; break; }
        if (is_target) { target = u; break; }
        for (int v : ladj[u]) {
            if (line_dead[v] || dist[v] != -1) continue;
            dist[v] = dist[u] + 1;
            parent[v] = u;
            q.enqueue(v);
        }
    }
    if (target < 0) return plan;

    // Zinciri geri kur (Stack ile ters çevir).
    ds::Stack<int> st;
    for (int cur = target; cur != -1; cur = parent[cur]) st.push(cur);
    while (!st.empty()) plan.line_chain.push_back(st.pop());
    plan.transfers = static_cast<int>(plan.line_chain.size()) - 1;
    plan.found = true;

    // Geçiş durakları: ardışık hatların ortak duraklarından ilkini seç
    // (beton güzergâhı leksikografik Dijkstra zaten optimum kurar; bu bilgi
    //  raporlama/CLI açıklaması içindir).
    for (std::size_t i = 1; i < plan.line_chain.size(); ++i) {
        int la = plan.line_chain[i - 1], lb = plan.line_chain[i];
        int via = -1;
        for (std::size_t s = 0; s < net.stops.size() && via < 0; ++s) {
            bool in_a = false, in_b = false;
            for (int l : net.stop_lines[s]) { if (l == la) in_a = true; if (l == lb) in_b = true; }
            if (in_a && in_b) via = static_cast<int>(s);
        }
        plan.via_stops.push_back(via);
    }
    return plan;
}

// ---------------------------------------------------------------------------
// 2) Durak grafında BFS — en az durak
// ---------------------------------------------------------------------------
Route bfs_fewest_stops(const Network& net, int from_stop, int to_stop) {
    Route r;
    r.mode = QueryMode::FewestStops;
    if (from_stop < 0 || to_stop < 0) {
        r.status = RouteStatus::UnknownStop;
        r.message = "Başlangıç veya varış durağı bulunamadı.";
        return r;
    }
    if (from_stop == to_stop) { r.stop_count = 1; return r; }

    const std::size_t ns = net.stops.size();
    ds::DynamicArray<int> dist(ns, -1);
    ds::DynamicArray<int> parent(ns, -1);
    ds::Queue<int> q;
    dist[from_stop] = 0;
    q.enqueue(from_stop);
    while (!q.empty()) {
        int u = q.dequeue();
        if (u == to_stop) break;
        for (const StopNeighbor& nb : net.stop_adj[u]) {
            if (net.rides[nb.ride].closed) continue;
            if (dist[nb.stop] != -1) continue;
            dist[nb.stop] = dist[u] + 1;
            parent[nb.stop] = u;
            q.enqueue(nb.stop);
        }
    }
    if (dist[to_stop] == -1) {
        r.status = RouteStatus::NoPath;
        r.message = "Yol bulunamadı (kapalı segmentler veya kopuk ağ).";
        return r;
    }

    // Durak yolu (Stack ile ters çevir).
    ds::Stack<int> st;
    for (int cur = to_stop; cur != -1; cur = parent[cur]) st.push(cur);
    ds::DynamicArray<int> path;
    while (!st.empty()) path.push_back(st.pop());

    // Her adım için sürüş kenarı seç; önceki hatla süreklilik tercih edilir
    // (durak sayısı değişmez, aktarma sayısı azalır).
    ds::DynamicArray<int> chosen_rides;
    int prev_line = -1;
    for (std::size_t i = 1; i < path.size(); ++i) {
        int a = path[i - 1], b = path[i];
        int pick = -1;
        if (prev_line >= 0) {
            int cont = net.find_ride(prev_line, a, b);
            if (cont >= 0 && !net.rides[cont].closed) pick = cont;
        }
        if (pick < 0) {
            for (const StopNeighbor& nb : net.stop_adj[a])
                if (nb.stop == b && !net.rides[nb.ride].closed) { pick = nb.ride; break; }
        }
        chosen_rides.push_back(pick);
        prev_line = net.rides[pick].line;
    }

    // Bacakları kur (ardışık aynı hat → tek bacak).
    Leg leg;
    bool have = false;
    double cong_weighted = 0;
    auto flush = [&]() { if (have) { r.legs.push_back(leg); have = false; } };
    for (std::size_t i = 0; i < chosen_rides.size(); ++i) {
        int ride = chosen_rides[i];
        const RideEdge& re = net.rides[ride];
        double eff = net.eff_time(ride);
        int c = net.congestion_of_ride(ride);
        if (!have || leg.line != re.line) {
            flush();
            if (i > 0) {
                Leg tr;
                tr.is_transfer = true;
                tr.from_stop = path[i];
                tr.to_stop = path[i];
                tr.walk_min = net.config.transfer_walk;
                r.legs.push_back(tr);
                r.transfers += 1;
                r.walk_min += tr.walk_min;
            }
            leg = Leg{};
            leg.line = re.line;
            leg.from_stop = path[i];
            have = true;
        }
        leg.to_stop = path[i + 1];
        leg.ride_min += eff;
        leg.hops += 1;
        r.ride_min += eff;
        r.hops += 1;
        r.ride_edges.push_back(ride);
        cong_weighted += c * eff;
    }
    flush();

    r.stop_count = static_cast<int>(path.size());
    r.total_min = r.ride_min + r.walk_min;
    r.congestion_score = r.ride_min > 0 ? cong_weighted / r.ride_min : 0;
    // Durum yolu (GUI için): seçilen kenarların durumlarını zincirle.
    for (std::size_t i = 0; i < chosen_rides.size(); ++i) {
        const RideEdge& re = net.rides[chosen_rides[i]];
        int pos_a = -1;
        const Line& ln = net.lines[re.line];
        for (std::size_t p = 0; p < ln.stop_ids.size(); ++p)
            if (net.stop_index_by_id(ln.stop_ids[p]) == path[i]) { pos_a = (int)p; break; }
        int st_a = net.line_state[re.line][pos_a];
        int st_b = net.line_state[re.line][pos_a + (path[i + 1] == re.to_stop ? 1 : -1)];
        if (i == 0) r.state_path.push_back(st_a);
        else if (r.state_path.back() != st_a) {
            // aktarma: ara durum (aynı durak, önceki hat) zaten zincirde; yenisini ekle
            r.state_path.push_back(st_a);
        }
        r.state_path.push_back(st_b);
    }
    return r;
}

} // namespace rotaist
