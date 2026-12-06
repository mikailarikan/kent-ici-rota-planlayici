#include "transit.hpp"
#include "nlohmann/json.hpp"
#include "../ds/deque.hpp"
#include "../ds/min_heap.hpp"
#include "../ds/stack.hpp"
#include <algorithm>
#include <cmath>
#include <fstream>
#include <limits>
#include <map>
#include <set>
#include <stdexcept>
#include <utility>

using nlohmann::json;

namespace rotaist::transit {
namespace {

json read(const std::string& p) {
    std::ifstream f(p);
    if (!f) throw std::runtime_error("Gerçek ağ dosyası açılamadı: " + p);
    json j;
    f >> j;
    return j;
}

void require(bool v, const std::string& s) {
    if (!v) throw std::runtime_error(s);
}

constexpr int kInf = std::numeric_limits<int>::max() / 4;

std::string route_signature(const Route& r) {
    std::string s;
    for (const Step& st : r.steps) {
        s += std::to_string(st.edge);
        s += ',';
    }
    return s;
}

} // namespace

std::string TransitGraph::mode_of_line(const std::string& line) {
    const std::string f = fold_tr(line);
    if (f.empty()) return "bilinmiyor";
    if (f == "b1" || f.find("marmaray") != std::string::npos) return "marmaray";
    if (f[0] == 'm') return "metro";
    if (f[0] == 't') return "tramvay";
    if (f[0] == 'v') return "vapur";
    if (f[0] == 'f') return "funikuler";
    return "bilinmiyor";
}

TransitGraph TransitGraph::load(const std::string& dir) {
    auto data = read(dir + "/mvp.json");
    auto geojson = read(dir + "/route_shapes.geojson");
    require(data.value("schema", "") == "rotaist.transit.mvp.v1", "Gerçek ağ şeması yanlış");
    require(geojson.value("type", "") == "FeatureCollection", "GeoJSON geçersiz");

    TransitGraph g;
    std::map<std::string, int> index;
    std::map<std::string, std::vector<geo::GeoPoint>> shapes;

    for (const auto& f : geojson.at("features")) {
        auto id = f.at("properties").at("id").get<std::string>();
        require(!shapes.count(id), "Yinelenen geometri ID");
        require(f.at("geometry").at("type") == "LineString", "LineString bekleniyor");
        std::vector<geo::GeoPoint> p;
        for (const auto& c : f.at("geometry").at("coordinates")) {
            require(c.is_array() && c.size() >= 2, "Koordinat eksik");
            geo::GeoPoint x{c.at(1).get<double>(), c.at(0).get<double>()};
            geo::world_from_wgs84(x);  // geçerlilik denetimi
            p.push_back(x);
        }
        require(p.size() >= 2, "Geometri eksik");
        shapes[id] = p;
    }

    for (const auto& s : data.at("stations")) {
        Station st;
        st.id = s.at("id").get<std::string>();
        st.name = s.at("name").get<std::string>();
        st.line = s.at("line").get<std::string>();
        st.mode = mode_of_line(st.line);
        st.district = s.value("district", std::string());
        st.source = s.at("source_url").get<std::string>();
        st.osm_id = s.at("osm_id").get<long long>();
        st.point = {s.at("lat").get<double>(), s.at("lon").get<double>()};
        geo::world_from_wgs84(st.point);
        if (s.contains("aliases") && s.at("aliases").is_array())
            for (const auto& a : s.at("aliases"))
                if (a.is_string()) st.aliases.push_back(a.get<std::string>());
        require(!st.id.empty() && !st.name.empty() && !st.line.empty() && st.osm_id > 0 &&
                    st.source.rfind("https://www.openstreetmap.org/", 0) == 0 && !index.count(st.id),
                "Geçersiz istasyon");
        index[st.id] = static_cast<int>(g.stations.size());
        g.stations.push_back(std::move(st));
    }
    require(!g.stations.empty(), "Gerçek ağda istasyon yok");

    std::set<std::string> ids;
    g.adjacency_.resize(g.stations.size());
    for (const auto& e : data.at("edges")) {
        Edge x;
        x.id = e.at("id").get<std::string>();
        x.kind = e.at("kind").get<std::string>();
        x.line = e.at("line").is_null() ? "" : e.at("line").get<std::string>();
        x.evidence = e.at("evidence_url").get<std::string>();
        x.bidirectional = e.at("bidirectional").get<bool>();
        auto a = e.at("from").get<std::string>();
        auto b = e.at("to").get<std::string>();
        require(index.count(a) && index.count(b) && a != b && ids.insert(x.id).second,
                "Geçersiz kenar");
        x.from = index[a];
        x.to = index[b];
        require(x.evidence.rfind("https://", 0) == 0, "Kanıtsız kenar");
        require(x.kind == "ride" || x.kind == "transfer", "Bilinmeyen kenar türü");
        if (x.kind == "ride") {
            auto id = e.at("geometry_id").get<std::string>();
            require(shapes.count(id) && x.line == g.stations[x.from].line &&
                        x.line == g.stations[x.to].line,
                    "Sürüş geometrisi/hat uyuşmuyor");
            x.shape = shapes[id];
            auto near = [](geo::GeoPoint p, geo::GeoPoint q) {
                return std::abs(p.lat - q.lat) < 0.00002 && std::abs(p.lon - q.lon) < 0.00002;
            };
            require(near(x.shape.front(), g.stations[x.from].point) &&
                        near(x.shape.back(), g.stations[x.to].point),
                    "Sürüş geometrisi uçları istasyonlarla uyuşmuyor");
        } else {
            require(e.at("geometry_id").is_null(), "Aktarma geometrisi doğrulanmadı");
        }
        int ei = static_cast<int>(g.edges.size());
        g.edges.push_back(std::move(x));
        g.adjacency_[g.edges.back().from].push_back(ei);
        if (g.edges.back().bidirectional) g.adjacency_[g.edges.back().to].push_back(ei);
    }
    g.build_search_index();
    return g;
}

void TransitGraph::build_search_index() {
    const std::size_t n = stations.size();
    name_norm_.resize(n);
    name_joined_.resize(n);
    name_tokens_.resize(n);
    for (std::size_t i = 0; i < n; ++i) {
        name_norm_[i] = normalize_key(stations[i].name);
        std::string joined;
        for (char c : name_norm_[i])
            if (c != ' ') joined += c;
        name_joined_[i] = joined;
        name_tokens_[i].clear();
        for (const std::string& tok : tokenize(name_norm_[i])) name_tokens_[i].push_back(tok);
    }
}

int TransitGraph::find_id(const std::string& id) const {
    for (std::size_t i = 0; i < stations.size(); ++i)
        if (stations[i].id == id) return static_cast<int>(i);
    return -1;
}

std::vector<SearchHit> TransitGraph::search(const std::string& text, std::size_t limit) const {
    std::vector<SearchHit> out;
    const std::string nq = normalize_key(text);
    const std::size_t n = stations.size();
    if (nq.empty() || n == 0 || limit == 0) return out;

    std::vector<int> score(n, 0);
    std::vector<MatchKind> kind(n, MatchKind::Substring);
    auto offer = [&](std::size_t i, int sc, MatchKind k) {
        if (sc > score[i]) { score[i] = sc; kind[i] = k; }
    };

    const auto qtoks = tokenize(nq);
    const std::string raw_fold = fold_tr(text);

    for (std::size_t i = 0; i < n; ++i) {
        const Station& s = stations[i];
        if (name_norm_[i] == nq) offer(i, 1000, MatchKind::ExactName);
        if (normalize_key(s.id) == nq) offer(i, 990, MatchKind::ExactId);
        for (const std::string& a : s.aliases) {
            const std::string an = normalize_key(a);
            if (an == nq) offer(i, 950, MatchKind::ExactAlias);
            else if (!nq.empty() && an.rfind(nq, 0) == 0) offer(i, 780, MatchKind::NamePrefix);
            else if (an.find(nq) != std::string::npos) offer(i, 580, MatchKind::Substring);
        }
        if (name_norm_[i].rfind(nq, 0) == 0) offer(i, 800, MatchKind::NamePrefix);

        // Kelime öneki: sorgunun TÜM kelimeleri birer istasyon kelimesinin öneki.
        bool all_tokens = !qtoks.empty();
        for (const std::string& qt : qtoks) {
            bool found = false;
            for (const std::string& tok : name_tokens_[i])
                if (tok.rfind(qt, 0) == 0) { found = true; break; }
            if (!found) { all_tokens = false; break; }
        }
        if (all_tokens) offer(i, 700, MatchKind::TokenPrefix);

        if (name_norm_[i].find(nq) != std::string::npos) offer(i, 600, MatchKind::Substring);

        // Kalıcı kimliğin parçası (örn. "910860019").
        if (!raw_fold.empty() && fold_tr(s.id).find(raw_fold) != std::string::npos)
            offer(i, 650, MatchKind::ExactId);

        const std::string line_norm = normalize_key(s.line);
        if (!line_norm.empty() && (line_norm == nq || line_norm.rfind(nq, 0) == 0))
            offer(i, 500, MatchKind::Line);
        const std::string mode_norm = normalize_key(s.mode);
        if (!mode_norm.empty() && (mode_norm == nq || mode_norm.rfind(nq, 0) == 0))
            offer(i, 450, MatchKind::Line);
        const std::string district_norm = normalize_key(s.district);
        if (!district_norm.empty() && district_norm.find(nq) != std::string::npos)
            offer(i, 520, MatchKind::District);
    }

    // Sınırlı fuzzy: yalnız güçlü sonuç azsa ve sorgu yeterince uzunsa.
    std::size_t strong = 0;
    for (int sc : score) if (sc >= 600) ++strong;
    if (strong < limit) {
        std::string joined;
        for (const std::string& t : qtoks) joined += t;
        if (joined.size() >= 3) {
            const int dmax = joined.size() <= 4 ? 1 : joined.size() <= 7 ? 2 : 3;
            for (std::size_t i = 0; i < n; ++i) {
                int d = edit_distance(joined, name_joined_[i], dmax);
                if (d < 0)
                    for (const std::string& tok : name_tokens_[i]) {
                        d = edit_distance(joined, tok, dmax);
                        if (d >= 0) break;
                    }
                if (d >= 0) offer(i, 300 - 40 * d, MatchKind::Fuzzy);
            }
        }
    }

    for (std::size_t i = 0; i < n; ++i)
        if (score[i] > 0) out.push_back(SearchHit{static_cast<int>(i), score[i], kind[i]});

    // Puan ↓, ad ↑, hat ↑, kimlik ↑. Aynı adlı farklı hatlar ayrı satır kalır.
    std::sort(out.begin(), out.end(), [&](const SearchHit& a, const SearchHit& b) {
        if (a.score != b.score) return a.score > b.score;
        if (name_norm_[a.station] != name_norm_[b.station])
            return name_norm_[a.station] < name_norm_[b.station];
        if (stations[a.station].line != stations[b.station].line)
            return stations[a.station].line < stations[b.station].line;
        return stations[a.station].id < stations[b.station].id;
    });
    if (out.size() > limit) out.resize(limit);
    return out;
}

std::vector<int> TransitGraph::search_ids(const std::string& text, std::size_t limit) const {
    std::vector<int> ids;
    for (const SearchHit& h : search(text, limit)) ids.push_back(h.station);
    return ids;
}

Route TransitGraph::reconstruct(int start, int goal, const std::vector<int>& parent,
                                const std::vector<int>& parent_edge) const {
    Route result;
    ds::Stack<Step> stack;
    for (int v = goal; v != start; v = parent[v]) {
        if (v < 0 || parent[v] < 0) throw std::runtime_error("Graf parent zinciri hatalı");
        stack.push(Step{parent_edge[v], parent[v], v});
    }
    std::set<std::string> names;
    names.insert(stations[start].name);
    while (!stack.empty()) {
        Step s = stack.pop();
        result.steps.push_back(s);
        const Edge& e = edges[s.edge];
        if (e.kind == "ride") ++result.ride_segments;
        else ++result.transfers;
        names.insert(stations[s.to].name);
    }
    result.service_point_visits = static_cast<int>(result.steps.size()) + 1;
    result.unique_named_stations = static_cast<int>(names.size());
    result.found = true;
    return result;
}

Route TransitGraph::route_least_stops(int start, int goal, int excluded) const {
    Route result;
    const int n = static_cast<int>(stations.size());
    if (start < 0 || goal < 0 || start >= n || goal >= n) return result;

    std::vector<int> dist(n, kInf), parent(n, -1), parent_edge(n, -1);
    ds::Deque<std::pair<int, int>> dq;  // (düğüm, mesafe)
    dist[start] = 0;
    dq.push_back({start, 0});
    while (!dq.empty()) {
        auto [u, du] = dq.pop_front();
        if (du != dist[u]) continue;  // bayat kayıt
        for (int id : adjacency_[u]) {
            if (id == excluded) continue;
            const Edge& e = edges[id];
            if (e.from != u && !e.bidirectional) continue;
            const int v = e.from == u ? e.to : e.from;
            const int w = e.kind == "ride" ? 1 : 0;
            const int nd = du + w;
            if (nd < dist[v]) {
                dist[v] = nd;
                parent[v] = u;
                parent_edge[v] = id;
                if (w == 0) dq.push_front({v, nd});
                else dq.push_back({v, nd});
            }
        }
    }
    if (dist[goal] == kInf) return result;
    return reconstruct(start, goal, parent, parent_edge);
}

Route TransitGraph::route_least_transfers(int start, int goal, int excluded) const {
    Route result;
    const int n = static_cast<int>(stations.size());
    if (start < 0 || goal < 0 || start >= n || goal >= n) return result;

    struct Item { int transfers, rides, node; };
    struct Cmp {
        bool operator()(const Item& a, const Item& b) const {
            if (a.transfers != b.transfers) return a.transfers > b.transfers;
            if (a.rides != b.rides) return a.rides > b.rides;
            return a.node > b.node;
        }
    };

    std::vector<int> dt(n, kInf), dr(n, kInf), parent(n, -1), parent_edge(n, -1);
    ds::MinHeap<Item, Cmp> heap;
    dt[start] = 0;
    dr[start] = 0;
    heap.push({0, 0, start});
    while (!heap.empty()) {
        Item it = heap.pop();
        if (it.transfers != dt[it.node] || it.rides != dr[it.node]) continue;  // bayat
        for (int id : adjacency_[it.node]) {
            if (id == excluded) continue;
            const Edge& e = edges[id];
            if (e.from != it.node && !e.bidirectional) continue;
            const int v = e.from == it.node ? e.to : e.from;
            const int nt = it.transfers + (e.kind == "transfer" ? 1 : 0);
            const int nr = it.rides + (e.kind == "ride" ? 1 : 0);
            if (nt < dt[v] || (nt == dt[v] && nr < dr[v])) {
                dt[v] = nt;
                dr[v] = nr;
                parent[v] = it.node;
                parent_edge[v] = id;
                heap.push({nt, nr, v});
            }
        }
    }
    if (dt[goal] == kInf) return result;
    return reconstruct(start, goal, parent, parent_edge);
}

Route TransitGraph::least_stops(int from, int to, int excluded_edge) const {
    return route_least_stops(from, to, excluded_edge);
}

Route TransitGraph::least_transfers(int from, int to, int excluded_edge) const {
    return route_least_transfers(from, to, excluded_edge);
}

std::vector<Route> TransitGraph::alternative_candidates(int from, int to, QueryMode mode,
                                                        const Route& selected,
                                                        int max_candidates) const {
    std::vector<Route> out;
    if (!selected.found || max_candidates <= 0) return out;

    std::set<std::string> seen;
    seen.insert(route_signature(selected));
    for (const Step& step : selected.steps) {
        Route cand = (mode == QueryMode::FewestTransfers)
                         ? least_transfers(from, to, step.edge)
                         : least_stops(from, to, step.edge);
        if (!cand.found) continue;
        if (seen.insert(route_signature(cand)).second) {
            out.push_back(std::move(cand));
            if (static_cast<int>(out.size()) >= max_candidates) break;
        }
    }

    std::sort(out.begin(), out.end(), [&](const Route& a, const Route& b) {
        if (mode == QueryMode::FewestTransfers) {
            if (a.transfers != b.transfers) return a.transfers < b.transfers;
            return a.ride_segments < b.ride_segments;
        }
        if (a.ride_segments != b.ride_segments) return a.ride_segments < b.ride_segments;
        return a.transfers < b.transfers;
    });
    return out;
}

} // namespace rotaist::transit
