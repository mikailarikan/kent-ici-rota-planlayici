// ============================================================================
// RotaİST — service/search.cpp
// StopSearchService implementasyonu. İndeksler kurulumda bir kez kurulur;
// sorgular salt okunur çalışır (GUI autocomplete her tuşta çağırır).
// ============================================================================
#include "search.hpp"
#include "../ds/sorting.hpp"
#include <algorithm>

namespace rotaist {

std::string normalize_key(const std::string& s) {
    std::string f = fold_tr(s);
    std::string out;
    out.reserve(f.size());
    bool last_space = true;  // baştaki boşlukları at
    for (char c : f) {
        bool alnum = (c >= 'a' && c <= 'z') || (c >= '0' && c <= '9');
        if (alnum) { out += c; last_space = false; }
        else if (!last_space) { out += ' '; last_space = true; }
    }
    if (!out.empty() && out.back() == ' ') out.pop_back();
    return out;
}

ds::DynamicArray<std::string> tokenize(const std::string& normalized) {
    ds::DynamicArray<std::string> out;
    std::size_t i = 0;
    while (i < normalized.size()) {
        std::size_t j = normalized.find(' ', i);
        if (j == std::string::npos) j = normalized.size();
        if (j > i) out.push_back(normalized.substr(i, j - i));
        i = j + 1;
    }
    return out;
}

int edit_distance(const std::string& a, const std::string& b, int max_dist) {
    const std::size_t n = a.size(), m = b.size();
    if (n == 0) return static_cast<int>(m) <= max_dist ? static_cast<int>(m) : -1;
    if (m == 0) return static_cast<int>(n) <= max_dist ? static_cast<int>(n) : -1;
    if (std::abs(static_cast<int>(n) - static_cast<int>(m)) > max_dist) return -1;
    // İki satırlık DP (O(min(n,m)) uzay).
    ds::DynamicArray<int> prev(m + 1), cur(m + 1);
    for (std::size_t j = 0; j <= m; ++j) prev[j] = static_cast<int>(j);
    for (std::size_t i = 1; i <= n; ++i) {
        cur[0] = static_cast<int>(i);
        int row_min = cur[0];
        for (std::size_t j = 1; j <= m; ++j) {
            int cost = a[i - 1] == b[j - 1] ? 0 : 1;
            cur[j] = std::min({prev[j] + 1, cur[j - 1] + 1, prev[j - 1] + cost});
            row_min = std::min(row_min, cur[j]);
        }
        if (row_min > max_dist) return -1;  // erken çıkış
        std::swap(prev, cur);
    }
    return prev[m] <= max_dist ? prev[m] : -1;
}

std::string describe_stop(const Network& net, int stop) {
    if (stop < 0 || stop >= static_cast<int>(net.stops.size())) return "?";
    const Stop& s = net.stops[stop];
    std::string out = s.name + " · " + s.district;
    if (stop < static_cast<int>(net.stop_lines.size()) && !net.stop_lines[stop].empty()) {
        out += " · ";
        bool first = true;
        for (int li : net.stop_lines[stop]) {
            if (!first) out += ", ";
            out += net.lines[li].id;
            first = false;
        }
    }
    return out;
}

namespace {
// "anahtar -> durak listesi" indeksine ekler (yoksa oluşturur).
void index_add(ds::HashMap<std::string, ds::DynamicArray<int>, ds::StringHash>& map,
               const std::string& key, int stop) {
    if (key.empty()) return;
    auto* p = map.find(key);
    if (!p) {
        map.insert_or_assign(key, ds::DynamicArray<int>{});
        p = map.find(key);
    }
    p->push_back(stop);
}
void index_add(ds::AvlTree<std::string, ds::DynamicArray<int>>& map,
               const std::string& key, int stop) {
    if (key.empty()) return;
    auto* p = map.find(key);
    if (!p) {
        map.insert(key, ds::DynamicArray<int>{});
        p = map.find(key);
    }
    p->push_back(stop);
}
} // namespace

StopSearchService::StopSearchService(const Network& net) : net_(net) {
    const std::size_t n = net_.stops.size();
    name_norm_.resize(n);
    name_joined_.resize(n);
    stop_tokens_.resize(n);
    for (std::size_t i = 0; i < n; ++i) {
        const Stop& s = net_.stops[i];
        std::string nk = normalize_key(s.name);
        name_norm_[i] = nk;
        std::string joined;
        for (char c : nk) if (c != ' ') joined += c;
        name_joined_[i] = joined;
        stop_tokens_[i] = tokenize(nk);
        index_add(exact_, nk, static_cast<int>(i));
        for (const std::string& al : s.aliases) index_add(alias_, normalize_key(al), static_cast<int>(i));
        for (const std::string& tok : stop_tokens_[i]) index_add(tokens_, tok, static_cast<int>(i));
        for (const std::string& tok : tokenize(normalize_key(s.district)))
            index_add(district_tokens_, tok, static_cast<int>(i));
    }
    // Hat kodu + ulaşım türü tokenları ("M4" -> M4 durakları, "vapur" -> V1/V2).
    for (std::size_t li = 0; li < net_.lines.size(); ++li) {
        const Line& ln = net_.lines[li];
        ds::DynamicArray<int> stops_on_line;
        for (int sid : ln.stop_ids) {
            int si = net_.stop_index_by_id(sid);
            if (si >= 0) stops_on_line.push_back(si);
        }
        for (const std::string& tok : tokenize(normalize_key(ln.id)))
            for (int si : stops_on_line) index_add(line_tokens_, tok, si);
        for (const std::string& tok : tokenize(normalize_key(ln.name)))
            for (int si : stops_on_line) index_add(line_tokens_, tok, si);
        for (const std::string& tok : tokenize(normalize_key(ln.mode)))
            for (int si : stops_on_line) index_add(line_tokens_, tok, si);
    }
}

ds::DynamicArray<SearchHit> StopSearchService::search(const std::string& query, std::size_t limit) const {
    ds::DynamicArray<SearchHit> out;
    const std::string nq = normalize_key(query);
    const std::size_t n = net_.stops.size();
    if (nq.empty() || n == 0) return out;

    ds::DynamicArray<int> score(n, 0);
    ds::DynamicArray<int> kind(n, -1);
    ds::DynamicArray<int> usage(n, 0);
    auto offer = [&](int stop, int sc, MatchKind k) {
        if (sc > score[stop]) { score[stop] = sc; kind[stop] = static_cast<int>(k); }
    };

    // 1) Tam ad / 2) Tam alternatif ad.
    if (const auto* p = exact_.find(nq)) for (int s : *p) offer(s, 1000, MatchKind::ExactName);
    if (const auto* p = alias_.find(nq)) for (int s : *p) offer(s, 950, MatchKind::ExactAlias);

    // 3) Ad öneki — Trie (Network::name_trie). Popülerlik burada toplanır.
    for (const auto& sug : net_.name_trie.suggestions(nq, n)) {
        offer(sug.value, 800, MatchKind::NamePrefix);
        usage[sug.value] = sug.count;
    }

    const auto qtoks = tokenize(nq);
    const int nqt = static_cast<int>(qtoks.size());

    // 4) Kelime öneki — AVL token indeksi, önek aralığı [t, t+"\x7f"].
    //    Çok kelimeli sorguda TÜM kelimeler eşleşmeli.
    {
        ds::DynamicArray<int> match(n, 0);
        for (const std::string& qt : qtoks) {
            const std::string hi = qt + "\x7f";
            ds::DynamicArray<int> seen(n, 0);
            tokens_.range(qt, hi, [&](const std::string&, const ds::DynamicArray<int>& stops) {
                for (int s : stops) if (!seen[s]) { seen[s] = 1; ++match[s]; }
            });
        }
        for (std::size_t s = 0; s < n; ++s)
            if (match[s] == nqt) offer(static_cast<int>(s), 700, MatchKind::TokenPrefix);
    }

    // 5) Alt dize (ad içinde geçer).
    for (std::size_t s = 0; s < n; ++s)
        if (name_norm_[s].find(nq) != std::string::npos) offer(static_cast<int>(s), 600, MatchKind::Substring);

    // 6) İlçe / 7) Hat — aynı önek aralığı mekanizması.
    auto tier = [&](const ds::AvlTree<std::string, ds::DynamicArray<int>>& idx, int sc, MatchKind k) {
        ds::DynamicArray<int> match(n, 0);
        for (const std::string& qt : qtoks) {
            const std::string hi = qt + "\x7f";
            ds::DynamicArray<int> seen(n, 0);
            idx.range(qt, hi, [&](const std::string&, const ds::DynamicArray<int>& stops) {
                for (int s : stops) if (!seen[s]) { seen[s] = 1; ++match[s]; }
            });
        }
        for (std::size_t s = 0; s < n; ++s)
            if (match[s] == nqt) offer(static_cast<int>(s), sc, k);
    };
    tier(district_tokens_, 500, MatchKind::District);
    tier(line_tokens_, 450, MatchKind::Line);

    // 8) Bulanık eşleşme — güçlü katmanlar yetersizse; tolerans sorgu uzunluğuna bağlı.
    std::size_t strong = 0;
    for (std::size_t s = 0; s < n; ++s) if (score[s] >= 600) ++strong;
    if (strong < limit) {
        std::string joined;
        for (const std::string& t : qtoks) joined += t;
        if (joined.size() >= 3) {
            const int dmax = joined.size() <= 4 ? 1 : joined.size() <= 7 ? 2 : 3;
            for (std::size_t s = 0; s < n; ++s) {
                int d = edit_distance(joined, name_joined_[s], dmax);
                if (d < 0)
                    for (const std::string& tok : stop_tokens_[s]) {
                        d = edit_distance(joined, tok, dmax);
                        if (d >= 0) break;
                    }
                if (d >= 0) offer(static_cast<int>(s), 300 - 40 * d, MatchKind::Fuzzy);
            }
        }
    }

    for (std::size_t s = 0; s < n; ++s)
        if (score[s] > 0)
            out.push_back(SearchHit{static_cast<int>(s), score[s], static_cast<MatchKind>(kind[s]), usage[s]});

    // Sıralama: puan ↓, popülerlik ↓ (yalnız eşit puanda), normalize ad ↑, id ↑ (deterministik).
    ds::quicksort(out, [&](const SearchHit& a, const SearchHit& b) {
        if (a.score != b.score) return a.score > b.score;
        if (a.usage != b.usage) return a.usage > b.usage;
        if (name_norm_[a.stop] != name_norm_[b.stop]) return name_norm_[a.stop] < name_norm_[b.stop];
        return net_.stops[a.stop].id < net_.stops[b.stop].id;
    });
    while (out.size() > limit) out.pop_back();
    return out;
}

ResolveResult StopSearchService::resolve(const std::string& query) const {
    ResolveResult r;
    std::size_t a = query.find_first_not_of(" \t\r\n");
    if (a == std::string::npos) return r;
    std::size_t b = query.find_last_not_of(" \t\r\n");
    const std::string t = query.substr(a, b - a + 1);

    // Sayısal sorgu → durak id'si.
    bool numeric = true;
    for (char c : t) if (c < '0' || c > '9') { numeric = false; break; }
    if (numeric) {
        int si = net_.stop_index_by_id(std::stoi(t));
        if (si >= 0) { r.kind = ResolveKind::Exact; r.stop = si; return r; }
    }

    // Tam ad / tam alias tekilse güvenilir çözüm; değilse aday listesi.
    const std::string nq = normalize_key(t);
    ds::DynamicArray<SearchHit> exact_hits;
    if (const auto* p = exact_.find(nq))
        for (int s : *p) exact_hits.push_back(SearchHit{s, 1000, MatchKind::ExactName, 0});
    if (const auto* p = alias_.find(nq))
        for (int s : *p) exact_hits.push_back(SearchHit{s, 950, MatchKind::ExactAlias, 0});
    if (exact_hits.size() == 1) {
        r.kind = ResolveKind::Exact;
        r.stop = exact_hits[0].stop;
        return r;
    }
    if (exact_hits.size() > 1) {
        r.kind = ResolveKind::Ambiguous;
        r.hits = std::move(exact_hits);
        return r;
    }

    r.hits = search(t, 10);
    r.kind = r.hits.empty() ? ResolveKind::NotFound : ResolveKind::Ambiguous;
    return r;
}

} // namespace rotaist
