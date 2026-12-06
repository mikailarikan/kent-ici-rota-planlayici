// ============================================================================
// RotaİST — algo/dijkstra.cpp
// ============================================================================
#include "dijkstra.hpp"
#include "../ds/min_heap.hpp"
#include "../ds/stack.hpp"
#include <limits>
#include <cmath>

namespace rotaist {

static constexpr double INF = 1e18;
static constexpr double EPS = 1e-9;

// ---------------------------------------------------------------------------
// Ortak geri kurulum: parent dizilerinden Route üretir.
// parent_wait[v]: v durumuna gelirken yapılan biniş beklemesi (kaynak/aktarma).
// Sürüş kenarlarında 0'dır; bekleme, takip eden sürüş bacağına yazılır.
// ---------------------------------------------------------------------------
static Route build_route(const Network& net, int from_stop, int to_stop, QueryMode mode,
                         bool timed, int depart, int best,
                         const ds::DynamicArray<int>& parent_state,
                         const ds::DynamicArray<int>& parent_ride,
                         const ds::DynamicArray<double>& parent_walk,
                         const ds::DynamicArray<double>& parent_wait) {
    Route r;
    r.mode = mode;
    r.timed = timed;
    r.depart = depart;

    // Parent zinciri hedeften kaynağa → Stack ile ters çevir (gerçek kullanım).
    ds::Stack<int> st;
    int cur = best;
    while (cur != -1) { st.push(cur); cur = parent_state[cur]; }
    ds::DynamicArray<int> path;
    while (!st.empty()) path.push_back(st.pop());
    r.state_path = path;

    if (path.size() <= 1) {           // kaynak = hedef
        r.stop_count = 1;
        return r;
    }

    // Bacakları kur: aynı hat üzerindeki ardışık sürüşler tek bacakta birleşir.
    Leg ride_leg;
    bool have_ride = false;
    double cong_weighted = 0;
    auto flush_ride = [&]() {
        if (have_ride) { r.legs.push_back(ride_leg); have_ride = false; }
    };
    for (std::size_t i = 1; i < path.size(); ++i) {
        int u = path[i - 1], v = path[i];
        int ride = parent_ride[v];
        if (ride >= 0) {
            const RideEdge& re = net.rides[ride];
            double eff = net.eff_time(ride);
            int c = net.congestion_of_ride(ride);
            if (!have_ride || ride_leg.line != re.line) {
                flush_ride();
                ride_leg = Leg{};
                ride_leg.line = re.line;
                ride_leg.from_stop = net.states[u].stop;
                ride_leg.wait_min = parent_wait[u];   // bu hatta binerken beklenen
                have_ride = true;
            }
            ride_leg.to_stop = net.states[v].stop;
            ride_leg.ride_min += eff;
            ride_leg.hops += 1;
            cong_weighted += c * eff;
            r.ride_edges.push_back(ride);
            r.ride_min += eff;
            r.hops += 1;
        } else {
            // Aktarma kenarı: yürüme; bekleme sonraki sürüş bacağına yazılacak.
            flush_ride();
            Leg tr;
            tr.is_transfer = true;
            tr.from_stop = net.states[u].stop;
            tr.to_stop = net.states[u].stop;
            tr.walk_min = parent_walk[v];
            r.legs.push_back(tr);
            r.transfers += 1;
            r.walk_min += tr.walk_min;
        }
    }
    flush_ride();

    // Beklemeleri bacaklardan topla (her sürüş bacağının biniş beklemesi).
    for (const Leg& leg : r.legs)
        if (!leg.is_transfer) r.wait_min += leg.wait_min;

    // Durak sayısı: ardışık aynı duraklar (aktarma) tek sayılır.
    int prev = -1;
    for (int s : path) {
        int stop = net.states[s].stop;
        if (stop != prev) { ++r.stop_count; prev = stop; }
    }
    r.total_min = r.ride_min + r.wait_min + r.walk_min;
    r.congestion_score = r.ride_min > 0 ? cong_weighted / r.ride_min : 0;
    (void)from_stop; (void)to_stop;
    return r;
}

// ---------------------------------------------------------------------------
// Skaler Dijkstra
// ---------------------------------------------------------------------------
Route dijkstra(const Network& net, int from_stop, int to_stop, const CostModel& cm) {
    Route fail;
    fail.mode = cm.mode;
    fail.timed = cm.timed;
    fail.depart = cm.depart;
    if (from_stop < 0 || to_stop < 0) {
        fail.status = RouteStatus::UnknownStop;
        fail.message = "Başlangıç veya varış durağı bulunamadı.";
        return fail;
    }
    if (from_stop == to_stop) {
        Route r;
        r.mode = cm.mode; r.timed = cm.timed; r.depart = cm.depart;
        r.stop_count = 1;
        return r;
    }

    const std::size_t n = net.states.size();
    ds::DynamicArray<double> dist(n, INF);       // arama maliyeti (ceza dahil)
    ds::DynamicArray<double> arrival(n, INF);    // gerçek varış saati (seferli mod)
    ds::DynamicArray<int> parent_state(n, -1);
    ds::DynamicArray<int> parent_ride(n, -1);
    ds::DynamicArray<double> parent_walk(n, 0);
    ds::DynamicArray<double> parent_wait(n, 0);

    using Rec = std::pair<double, int>;          // (maliyet, durum)
    ds::MinHeap<Rec> pq;

    // Kaynak: duraktaki tüm hat durumları (ilk biniş beklemesi dahil).
    for (int s : net.stop_states[from_stop]) {
        double wait = 0;
        if (cm.timed) {
            int board = net.next_departure(net.states[s].line, cm.depart);
            wait = board - cm.depart;
        }
        double c0 = cm.alpha * wait;
        dist[s] = c0;
        arrival[s] = cm.timed ? cm.depart + wait : 0;
        parent_wait[s] = wait;
        pq.push({c0, s});
    }

    int best = -1;
    while (!pq.empty()) {
        auto [d, u] = pq.pop();
        if (d > dist[u] + EPS) continue;         // bayat kayıt (tembel silme)
        if (net.states[u].stop == to_stop) { best = u; break; }
        for (const SEdge& e : net.adj[u]) {
            double w = 0, wait = 0, walk = 0, new_arrival = arrival[u];
            int ride_id = -1;
            if (e.transfer) {
                walk = e.walk;
                if (cm.timed) {
                    int t_at = static_cast<int>(std::lround(arrival[u] + walk));
                    int board = net.next_departure(net.states[e.to].line, t_at);
                    wait = board - t_at;
                    new_arrival = board;
                } else {
                    new_arrival = arrival[u] + walk;
                }
                w = cm.alpha * (walk + wait) + cm.beta;
            } else {
                const RideEdge& re = net.rides[e.ride];
                if (re.closed) continue;
                ride_id = e.ride;
                double eff = net.eff_time(e.ride);
                double pen = cm.penalties ? (*cm.penalties)[e.ride] : 1.0;
                int c = net.congestion_of_ride(e.ride);
                new_arrival = arrival[u] + eff;
                // Cezalar yalnızca ARAMA maliyetini etkiler; gerçek süre değişmez.
                w = cm.alpha * eff * pen + cm.gamma * c;
            }
            double nd = d + w;
            if (nd < dist[e.to] - EPS) {
                dist[e.to] = nd;
                arrival[e.to] = new_arrival;
                parent_state[e.to] = u;
                parent_ride[e.to] = ride_id;
                parent_walk[e.to] = walk;
                parent_wait[e.to] = wait;
                pq.push({nd, e.to});
            }
        }
    }

    if (best < 0) {
        fail.status = RouteStatus::NoPath;
        fail.message = "Yol bulunamadı (kapalı segmentler veya kopuk ağ).";
        return fail;
    }
    return build_route(net, from_stop, to_stop, cm.mode, cm.timed, cm.depart, best,
                       parent_state, parent_ride, parent_walk, parent_wait);
}

// ---------------------------------------------------------------------------
// Leksikografik Dijkstra: (aktarma, süre)
// ---------------------------------------------------------------------------
namespace {
struct LexRec {
    int transfers;
    double time;
    int node;
};
struct LexCmp {
    bool operator()(const LexRec& a, const LexRec& b) const {
        if (a.transfers != b.transfers) return a.transfers < b.transfers;
        if (std::abs(a.time - b.time) > EPS) return a.time < b.time;
        return a.node < b.node;
    }
};
} // namespace

Route dijkstra_lex(const Network& net, int from_stop, int to_stop) {
    Route fail;
    fail.mode = QueryMode::FewestTransfers;
    if (from_stop < 0 || to_stop < 0) {
        fail.status = RouteStatus::UnknownStop;
        fail.message = "Başlangıç veya varış durağı bulunamadı.";
        return fail;
    }
    if (from_stop == to_stop) {
        Route r; r.mode = QueryMode::FewestTransfers; r.stop_count = 1;
        return r;
    }
    const std::size_t n = net.states.size();
    ds::DynamicArray<int> d_tr(n, 1000000);
    ds::DynamicArray<double> d_tm(n, INF);
    ds::DynamicArray<int> parent_state(n, -1);
    ds::DynamicArray<int> parent_ride(n, -1);
    ds::DynamicArray<double> parent_walk(n, 0);
    ds::DynamicArray<double> parent_wait(n, 0);
    ds::MinHeap<LexRec, LexCmp> pq;

    for (int s : net.stop_states[from_stop]) {
        d_tr[s] = 0; d_tm[s] = 0;
        pq.push(LexRec{0, 0, s});
    }
    int best = -1;
    while (!pq.empty()) {
        LexRec rec = pq.pop();
        int u = rec.node;
        if (rec.transfers > d_tr[u]) continue;
        if (rec.transfers == d_tr[u] && rec.time > d_tm[u] + EPS) continue;
        if (net.states[u].stop == to_stop) { best = u; break; }
        for (const SEdge& e : net.adj[u]) {
            int ntr = d_tr[u];
            double ntm = d_tm[u];
            int ride_id = -1;
            double walk = 0;
            if (e.transfer) {
                ntr += 1;
                ntm += e.walk;
                walk = e.walk;
            } else {
                if (net.rides[e.ride].closed) continue;
                ride_id = e.ride;
                ntm += net.eff_time(e.ride);
            }
            if (ntr < d_tr[e.to] || (ntr == d_tr[e.to] && ntm < d_tm[e.to] - EPS)) {
                d_tr[e.to] = ntr;
                d_tm[e.to] = ntm;
                parent_state[e.to] = u;
                parent_ride[e.to] = ride_id;
                parent_walk[e.to] = walk;
                parent_wait[e.to] = 0;
                pq.push(LexRec{ntr, ntm, e.to});
            }
        }
    }
    if (best < 0) {
        fail.status = RouteStatus::NoPath;
        fail.message = "Yol bulunamadı (kapalı segmentler veya kopuk ağ).";
        return fail;
    }
    return build_route(net, from_stop, to_stop, QueryMode::FewestTransfers, false, -1, best,
                       parent_state, parent_ride, parent_walk, parent_wait);
}

} // namespace rotaist
