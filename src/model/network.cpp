// ============================================================================
// RotaİST — model/network.cpp
// Graf kurulumu, indeksleme, yoğunluk ve sefer mantığı.
// ============================================================================
#include "network.hpp"
#include <stdexcept>
#include <cmath>

namespace rotaist {

// Config: moda göre saat profili (yoksa "default", o da yoksa 0).
int Config::profile_level(const std::string& mode_folded, int minutes) const {
    auto lookup = [&](const std::string& m) -> int {
        for (std::size_t i = 0; i < profile_modes.size(); ++i) {
            if (profile_modes[i] != m) continue;
            for (const HourLevel& hl : profile_levels[i])
                if (minutes >= hl.from_min && minutes < hl.to_min) return hl.level;
            return 0;
        }
        return -1;   // profil yok
    };
    int v = lookup(mode_folded);
    if (v >= 0) return v;
    v = lookup("default");
    return v >= 0 ? v : 0;
}

void Network::build() {
    const std::size_t ns = stops.size(), nl = lines.size();

    // -- İndeksler: sıralı id dizisi (binary search) + AVL + hash + trie --
    sorted_ids.clear(); sorted_pos.clear();
    for (std::size_t i = 0; i < ns; ++i) { sorted_ids.push_back(stops[i].id); sorted_pos.push_back(static_cast<int>(i)); }
    // id'ye göre sırala (quicksort, paralel diziyi birlikte taşıyarak)
    {
        ds::DynamicArray<std::pair<int,int>> tmp;
        for (std::size_t i = 0; i < ns; ++i) tmp.push_back({sorted_ids[i], sorted_pos[i]});
        ds::quicksort(tmp, [](const std::pair<int,int>& a, const std::pair<int,int>& b){ return a.first < b.first; });
        for (std::size_t i = 0; i < ns; ++i) { sorted_ids[i] = tmp[i].first; sorted_pos[i] = tmp[i].second; }
    }
    for (std::size_t i = 0; i < ns; ++i) {
        std::string key = fold_tr(stops[i].name);
        name_avl.insert(key, static_cast<int>(i));
        name_hash.insert_or_assign(key, static_cast<int>(i));
        name_trie.insert(stops[i].name, static_cast<int>(i));
    }
    for (std::size_t i = 0; i < nl; ++i)
        line_hash.insert_or_assign(fold_tr(lines[i].id), static_cast<int>(i));

    // -- Durumlar: (durak, hat, pozisyon) --
    states.clear(); line_state.clear();
    stop_states.clear(); stop_states.resize(ns);
    stop_lines.clear(); stop_lines.resize(ns);
    for (std::size_t l = 0; l < nl; ++l) {
        ds::DynamicArray<int> pos_map;
        const Line& ln = lines[l];
        for (std::size_t p = 0; p < ln.stop_ids.size(); ++p) {
            int si = stop_index_by_id(ln.stop_ids[p]);
            if (si < 0) throw std::runtime_error("Hat " + ln.id + ": bilinmeyen durak id " + std::to_string(ln.stop_ids[p]));
            int st = static_cast<int>(states.size());
            states.push_back(State{si, static_cast<int>(l), static_cast<int>(p)});
            pos_map.push_back(st);
            stop_states[si].push_back(st);
            stop_lines[si].push_back(static_cast<int>(l));
        }
        line_state.push_back(std::move(pos_map));
    }

    // -- Sürüş kenarları (çift yön tek kayıt) --
    rides.clear();
    for (std::size_t l = 0; l < nl; ++l) {
        const Line& ln = lines[l];
        for (std::size_t p = 0; p + 1 < ln.stop_ids.size(); ++p) {
            RideEdge re;
            re.line = static_cast<int>(l);
            re.pos = static_cast<int>(p);
            re.from_stop = stop_index_by_id(ln.stop_ids[p]);
            re.to_stop = stop_index_by_id(ln.stop_ids[p + 1]);
            re.base_time = ln.seg_times[p];
            rides.push_back(re);
        }
    }

    // -- Durum grafı adjacency: sürüş + aktarma kenarları --
    adj.clear(); adj.resize(states.size());
    for (std::size_t r = 0; r < rides.size(); ++r) {
        const RideEdge& re = rides[r];
        int a = line_state[re.line][re.pos];
        int b = line_state[re.line][re.pos + 1];
        adj[a].push_back(SEdge{b, false, static_cast<int>(r), 0});
        adj[b].push_back(SEdge{a, false, static_cast<int>(r), 0});
    }
    for (std::size_t s = 0; s < ns; ++s) {
        const auto& sts = stop_states[s];
        for (std::size_t i = 0; i < sts.size(); ++i)
            for (std::size_t j = 0; j < sts.size(); ++j)
                if (i != j)
                    adj[sts[i]].push_back(SEdge{sts[j], true, -1, config.transfer_walk});
    }

    // -- Durak grafı (en az durak BFS'i için) --
    stop_adj.clear(); stop_adj.resize(ns);
    for (std::size_t r = 0; r < rides.size(); ++r) {
        const RideEdge& re = rides[r];
        stop_adj[re.from_stop].push_back(StopNeighbor{re.to_stop, static_cast<int>(r)});
        stop_adj[re.to_stop].push_back(StopNeighbor{re.from_stop, static_cast<int>(r)});
    }

    // -- Hat içi prefix-sum: iki pozisyon arası süre O(1) --
    line_prefix.clear();
    for (std::size_t l = 0; l < nl; ++l) {
        ds::DynamicArray<double> pref;
        pref.push_back(0.0);
        for (double t : lines[l].seg_times) pref.push_back(pref.back() + t);
        line_prefix.push_back(std::move(pref));
    }

    // -- Sefer dizileri: servis penceresi + headway (sıralı → binary search) --
    timetables.clear();
    for (std::size_t l = 0; l < nl; ++l) {
        const Line& ln = lines[l];
        ds::DynamicArray<int> tt;
        for (int t = ln.service_start; t <= ln.service_end; t += ln.headway) tt.push_back(t);
        timetables.push_back(std::move(tt));
    }

    line_congestion.clear(); line_congestion.resize(nl, -1);
}

int Network::stop_index_by_id(int id) const {
    long long pos = ds::find_index(sorted_ids, id);
    return pos >= 0 ? sorted_pos[pos] : -1;
}

int Network::stop_index_by_name(const std::string& name) const {
    const int* p = name_hash.find(fold_tr(name));
    return p ? *p : -1;
}

int Network::line_index(const std::string& id) const {
    const int* p = line_hash.find(fold_tr(id));
    return p ? *p : -1;
}

int Network::resolve_stop(const std::string& text) const {
    // Tamamı rakam ise id olarak dene; değilse ad.
    bool numeric = !text.empty();
    for (char c : text) if (c < '0' || c > '9') { numeric = false; break; }
    if (numeric) {
        int si = stop_index_by_id(std::stoi(text));
        if (si >= 0) return si;
    }
    return stop_index_by_name(text);
}

int Network::congestion_of_ride(int ride_id) const {
    const RideEdge& re = rides[ride_id];
    if (re.congestion_override >= 0) return re.congestion_override;
    int lc = line_congestion[re.line];
    if (lc >= 0) return lc;
    if (current_minutes >= 0)
        return config.profile_level(fold_tr(lines[re.line].mode), current_minutes);
    return 0;
}

double Network::eff_time(int ride_id) const {
    const RideEdge& re = rides[ride_id];
    double sens = lines[re.line].congestion_sensitivity;
    int c = congestion_of_ride(ride_id);
    return re.base_time * (1.0 + sens * c);
}

double Network::ride_time_between(int line, int pos_a, int pos_b) const {
    const auto& pref = line_prefix[line];
    double d = pref[pos_b] - pref[pos_a];
    return d < 0 ? -d : d;
}

int Network::next_departure(int line, int t) const {
    const auto& tt = timetables[line];
    if (tt.empty()) throw std::runtime_error("Hat " + lines[line].id + ": sefer dizisi boş");
    std::size_t i = ds::lower_bound(tt, t);
    if (i < tt.size()) return tt[i];
    return tt[0] + 24 * 60;   // servis bitti → ertesi gün ilk sefer
}

int Network::find_ride(int line, int stop_a, int stop_b) const {
    const Line& ln = lines[line];
    int pa = -1, pb = -1;
    for (std::size_t p = 0; p < ln.stop_ids.size(); ++p) {
        int si = stop_index_by_id(ln.stop_ids[p]);
        if (si == stop_a) pa = static_cast<int>(p);
        if (si == stop_b) pb = static_cast<int>(p);
    }
    if (pa < 0 || pb < 0 || std::abs(pa - pb) != 1) return -1;
    int pos = pa < pb ? pa : pb;
    // rides dizisinde hatların segmentleri sırayla: hat başlangıç ofsetini bul
    int off = 0;
    for (int l = 0; l < line; ++l) off += static_cast<int>(lines[l].stop_ids.size()) - 1;
    return off + pos;
}

int Network::component_count() const {
    ds::DynamicArray<bool> seen(stops.size(), false);
    int comps = 0;
    ds::Queue<int> q;
    for (std::size_t s = 0; s < stops.size(); ++s) {
        if (seen[s]) continue;
        ++comps;
        seen[s] = true;
        q.enqueue(static_cast<int>(s));
        while (!q.empty()) {
            int u = q.dequeue();
            for (const StopNeighbor& nb : stop_adj[u]) {
                if (rides[nb.ride].closed) continue;
                if (!seen[nb.stop]) { seen[nb.stop] = true; q.enqueue(nb.stop); }
            }
        }
    }
    return comps;
}

std::size_t Network::transfer_edge_count() const {
    std::size_t n = 0;
    for (const auto& list : adj)
        for (const SEdge& e : list)
            if (e.transfer) ++n;
    return n;
}

} // namespace rotaist
