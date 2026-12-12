#include "place_index.hpp"

#include <algorithm>
#include <cmath>
#include <cstring>
#include <fstream>
#include <sstream>
#include <string_view>

namespace rotaist::places {
namespace {

constexpr int kStrongMatch = 1750;
constexpr int kCategoryBoost = 700;

std::vector<std::string> split_tokens(const std::string& s) {
    std::vector<std::string> out;
    std::size_t i = 0;
    while (i < s.size()) {
        std::size_t j = s.find(' ', i);
        if (j == std::string::npos) j = s.size();
        if (j > i) out.push_back(s.substr(i, j - i));
        i = j + 1;
    }
    return out;
}

std::string remove_spaces(const std::string& s) {
    std::string out;
    out.reserve(s.size());
    for (char c : s)
        if (c != ' ') out += c;
    return out;
}

// "AVM", "Üniversite", "Hastane" gibi kategori kelimeleri de aramada
// eşleşir; kullanıcı "cevahir avm" yazınca kategori yardımcı olur.
bool category_word(const std::string& t) {
    static const char* words[] = {
        "avm", "universite", "kampus", "hastane", "okul", "eczane", "belediye",
        "park", "iskele", "otogar", "havalimani", "terminal", "muzе", "muze",
        "otel", "restoran", "kafe", "magaza", "market", "sokak", "cadde",
        "mahalle", "semt", "ilce", "kopru", "meydan", "istasyon", "metro"
    };
    for (const char* w : words)
        if (t == w) return true;
    return false;
}

} // namespace

bool PlaceIndex::load(const std::string& path, std::string* error) {
    std::ifstream f(path, std::ios::binary);
    if (!f) {
        if (error) *error = "Yer/adres veri paketi bulunamadı: " + path +
                            " (çevrimdışı durak araması çalışmaya devam eder).";
        return false;
    }
    std::string data((std::istreambuf_iterator<char>(f)), std::istreambuf_iterator<char>());
    items_.clear();
    items_.reserve(data.size() / 70 + 16);

    const char* p = data.data();
    const char* end = p + data.size();
    while (p < end) {
        const char* eol = static_cast<const char*>(std::memchr(p, '\n', static_cast<std::size_t>(end - p)));
        if (!eol) eol = end;
        if (eol > p) {
            std::string_view line(p, static_cast<std::size_t>(eol - p));
            if (!line.empty() && line.back() == '\r') line.remove_suffix(1);
            std::string_view col[9];
            int n = 0;
            std::size_t start = 0;
            for (std::size_t i = 0; i <= line.size() && n < 9; ++i) {
                if (i == line.size() || line[i] == '\t') {
                    col[n++] = line.substr(start, i - start);
                    start = i + 1;
                }
            }
            if (n >= 6) {
                Place pl;
                pl.kind = kind_of_code(std::string(col[0]));
                pl.category = std::string(col[1]);
                pl.name = std::string(col[2]);
                try {
                    pl.lat = std::stod(std::string(col[3]));
                    pl.lon = std::stod(std::string(col[4]));
                } catch (...) {
                    p = eol + 1;
                    continue;
                }
                if (n > 5) pl.district = std::string(col[5]);
                if (n > 6) pl.neighborhood = std::string(col[6]);
                if (n > 7) pl.street = std::string(col[7]);
                if (n > 8) pl.house = std::string(col[8]);
                if (!pl.name.empty() && std::isfinite(pl.lat) && std::isfinite(pl.lon))
                    items_.push_back(std::move(pl));
            }
        }
        p = eol + 1;
    }
    build_indices();
    return !items_.empty();
}

bool PlaceIndex::load_stop_districts(const std::string& path, std::string* error) {
    std::ifstream f(path, std::ios::binary);
    if (!f) {
        if (error) *error = "Durak ilçe dosyası bulunamadı: " + path;
        return false;
    }
    stop_districts_.clear();
    std::string line;
    while (std::getline(f, line)) {
        if (!line.empty() && line.back() == '\r') line.pop_back();
        if (line.empty()) continue;
        std::size_t a = line.find('\t');
        if (a == std::string::npos) continue;
        std::size_t b = line.find('\t', a + 1);
        const std::string id = line.substr(0, a);
        const std::string district = line.substr(a + 1, (b == std::string::npos ? line.size() : b) - a - 1);
        const std::string neighborhood = b == std::string::npos ? std::string() : line.substr(b + 1);
        if (!id.empty()) stop_districts_[id] = {district, neighborhood};
    }
    return !stop_districts_.empty();
}

std::string PlaceIndex::stop_district(const std::string& id) const {
    auto it = stop_districts_.find(id);
    return it == stop_districts_.end() ? std::string() : it->second.first;
}

std::string PlaceIndex::stop_neighborhood(const std::string& id) const {
    auto it = stop_districts_.find(id);
    return it == stop_districts_.end() ? std::string() : it->second.second;
}

std::size_t PlaceIndex::count_kind(PlaceKind k) const {
    std::size_t n = 0;
    for (const Place& p : items_)
        if (p.kind == k) ++n;
    return n;
}

void PlaceIndex::build_indices() {
    norm_.resize(items_.size());
    joined_.resize(items_.size());
    by_name_.resize(items_.size());
    tokens_.clear();
    for (std::size_t i = 0; i < items_.size(); ++i) {
        norm_[i] = normalize_key(items_[i].name);
        joined_[i] = remove_spaces(norm_[i]);
        by_name_[i] = static_cast<int>(i);
        for (const std::string& t : split_tokens(norm_[i])) tokens_[t].push_back(static_cast<int>(i));
        if (items_[i].kind == PlaceKind::Address || items_[i].kind == PlaceKind::Street) {
            for (const std::string& t : split_tokens(normalize_key(items_[i].street)))
                tokens_[t].push_back(static_cast<int>(i));
        }
        for (const std::string& t : split_tokens(normalize_key(items_[i].category)))
            if (category_word(t)) tokens_[t].push_back(static_cast<int>(i));
    }
    std::sort(by_name_.begin(), by_name_.end(), [&](int a, int b) {
        return norm_[static_cast<std::size_t>(a)] < norm_[static_cast<std::size_t>(b)];
    });
    for (auto& kv : tokens_) {
        auto& v = kv.second;
        std::sort(v.begin(), v.end());
        v.erase(std::unique(v.begin(), v.end()), v.end());
    }
}

int PlaceIndex::score_item(int index, const std::string& q,
                           const std::vector<std::string>& qtoks,
                           const std::string& qjoined, bool allow_fuzzy) const {
    const std::size_t i = static_cast<std::size_t>(index);
    const Place& p = items_[i];
    const std::string& nn = norm_[i];
    const std::string& nj = joined_[i];
    int score = 0;

    // Skor bantları: tam ad her zaman uzun/çok kelimeli kayıtların önünde
    // kalır (ör. "Kadıköy" ilçesi, "... Kadıköy ..." adlı onlarca POI'den önce).
    if (nn == q) return 2000 + (p.kind == PlaceKind::Place ? 30 : 0);
    if (nj == qjoined && !qjoined.empty()) return 1900;
    if (q.size() >= 2 && nn.rfind(q, 0) == 0) score = 1800;
    else if (qjoined.size() >= 4 && nj.rfind(qjoined, 0) == 0) score = 1750;
    else if (allow_fuzzy && qjoined.size() >= 5 &&
             std::abs(static_cast<int>(nj.size()) - static_cast<int>(qjoined.size())) <= 2) {
        const int maxd = qjoined.size() <= 6 ? 1 : 2;
        const int d = damerau_distance(qjoined, nj, maxd);
        if (d >= 0) score = 1500 - d * 60;   // "istinye prk" -> "istinyepark"
    }

    // Kelime bazlı kapsam: her sorgu kelimesi ad, cadde, kategori veya
    // ilçe/mahalle alanlarından birinde karşılık bulmalı.
    const auto name_toks = split_tokens(nn);
    std::vector<std::string> other_toks;
    for (const std::string& t : split_tokens(normalize_key(p.street))) other_toks.push_back(t);
    for (const std::string& t : split_tokens(normalize_key(p.category))) other_toks.push_back(t);
    for (const std::string& t : split_tokens(normalize_key(p.district))) other_toks.push_back(t);
    for (const std::string& t : split_tokens(normalize_key(p.neighborhood))) other_toks.push_back(t);

    int matched = 0, sum = 0, strong = 0;
    for (const std::string& qt : qtoks) {
        int best = 0;
        bool strong_tok = false;
        for (const std::string& t : name_toks) {
            if (t == qt) { best = std::max(best, 1000); strong_tok = true; }
            else if (t.rfind(qt, 0) == 0) { best = std::max(best, 900); }
            else if (allow_fuzzy && qt.size() >= 3 && std::abs((int)t.size() - (int)qt.size()) <= 2) {
                const int maxd = qt.size() <= 4 ? 1 : 2;
                const int d = damerau_distance(qt, t, maxd);
                if (d >= 0) best = std::max(best, 560 - d * 60);
            }
        }
        for (const std::string& t : other_toks) {
            if (t == qt) { best = std::max(best, kCategoryBoost); strong_tok = true; break; }
            if (t.rfind(qt, 0) == 0) { best = std::max(best, 660); break; }
        }
        if (best == 0) return 0;
        if (strong_tok) ++strong;
        ++matched;
        sum += best;
    }
    if (matched != static_cast<int>(qtoks.size())) return 0;
    const int avg = sum / std::max<int>(1, matched);
    int word_score = avg + 15 * matched + 5 * strong;
    if (word_score > 1300) word_score = 1300;   // önek/tam bantlarının altında kal
    if (word_score > score) score = word_score;

    // Tek kelimelik sorguda adın içinde geçme (ör. "kadıköy" başka adda).
    if (score == 0 && q.size() >= 3 && nn.find(q) != std::string::npos) score = 900;

    if (score <= 0) return 0;
    // Kategori ve tür küçük bir öncelik katar; sıralamayı tek başına belirlemez.
    if (p.kind == PlaceKind::Place) score += 25;
    else if (p.kind == PlaceKind::Poi) {
        if (p.category == "AVM" || p.category == "Üniversite" || p.category == "Hastane" ||
            p.category == "Havalimanı" || p.category == "Otogar" || p.category == "İskele" ||
            p.category == "Belediye" || p.category == "Müze" || p.category == "Park" ||
            p.category == "İstasyon")
            score += 18;
        else
            score += 6;
    } else if (p.kind == PlaceKind::Address) {
        score -= 20;
    }
    return score;
}

void PlaceIndex::collect_prefix(const std::string& q, std::vector<Scored>& out,
                                std::vector<char>& seen) const {
    auto it = std::lower_bound(by_name_.begin(), by_name_.end(), q,
                               [&](int idx, const std::string& v) {
                                   return norm_[static_cast<std::size_t>(idx)] < v;
                               });
    int taken = 0;
    for (; it != by_name_.end() && taken < 400; ++it, ++taken) {
        const int idx = *it;
        if (norm_[static_cast<std::size_t>(idx)].rfind(q, 0) != 0) break;
        if (!seen[static_cast<std::size_t>(idx)]) {
            seen[static_cast<std::size_t>(idx)] = 1;
            out.push_back({idx, 0, MatchKind::NamePrefix, false});
        }
    }
}

void PlaceIndex::collect_tokens(const std::vector<std::string>& qtoks, bool allow_fuzzy,
                                std::vector<Scored>& out, std::vector<char>& seen) const {
    // Önek aralıkları: her sorgu kelimesi için [tok, tok + 0xFF).
    for (const std::string& qt : qtoks) {
        if (qt.empty()) continue;
        std::string hi = qt;
        hi.back() = static_cast<char>(static_cast<unsigned char>(hi.back()) + 1);
        auto lo_it = tokens_.lower_bound(qt);
        auto hi_it = tokens_.lower_bound(hi);
        for (auto it = lo_it; it != hi_it; ++it) {
            for (int idx : it->second) {
                const std::size_t u = static_cast<std::size_t>(idx);
                if (!seen[u]) { seen[u] = 1; out.push_back({idx, 0, MatchKind::TokenPrefix, false}); }
            }
        }
    }
    if (!allow_fuzzy) return;
    // Fuzzy token adayları: ilk harf aynı, uzunluk ±2. Tüm sözlük taranmaz.
    for (const std::string& qt : qtoks) {
        if (qt.size() < 3) continue;
        const int maxd = qt.size() <= 4 ? 1 : 2;
        int comparisons = 0;
        for (auto it = tokens_.lower_bound(std::string(1, qt[0]));
             it != tokens_.end() && comparisons < 4000; ++it) {
            if (it->first.empty() || it->first[0] != qt[0]) break;
            ++comparisons;
            if (std::abs((int)it->first.size() - (int)qt.size()) > 2) continue;
            if (damerau_distance(qt, it->first, maxd) < 0) continue;
            for (int idx : it->second) {
                const std::size_t u = static_cast<std::size_t>(idx);
                if (!seen[u]) { seen[u] = 1; out.push_back({idx, 0, MatchKind::Fuzzy, true}); }
            }
        }
    }
}

std::vector<PlaceHit> PlaceIndex::search(const std::string& query, PlaceFilter filter,
                                         std::size_t limit) const {
    std::vector<PlaceHit> hits;
    const std::string q = normalize_key(query);
    if (q.empty() || items_.empty() || filter == PlaceFilter::Stops) return hits;
    const std::vector<std::string> qtoks = split_tokens(q);
    const std::string qjoined = remove_spaces(q);
    const bool allow_fuzzy = q.size() >= 3 && qtoks.size() <= 5;

    std::vector<char> seen(items_.size(), 0);
    std::vector<Scored> cand;
    cand.reserve(512);
    collect_prefix(q, cand, seen);
    collect_tokens(qtoks, allow_fuzzy, cand, seen);

    std::vector<PlaceHit> scored;
    scored.reserve(cand.size());
    for (const Scored& c : cand) {
        const std::size_t u = static_cast<std::size_t>(c.index);
        if (!filter_ok(items_[u].kind, filter)) continue;
        const int s = score_item(c.index, q, qtoks, qjoined, allow_fuzzy);
        if (s > 0) scored.push_back({c.index, s, c.match, c.fuzzy});
    }
    // Tam ad içinde geçme yedeği: aday üretimi boş kaldıysa sınırlı tarama.
    if (scored.size() < limit && q.size() >= 3) {
        int checked = 0;
        for (std::size_t i = 0; i < items_.size() && checked < 4000; ++i, ++checked) {
            if (seen[i] || !filter_ok(items_[i].kind, filter)) continue;
            if (norm_[i].find(q) == std::string::npos) continue;
            const int s = score_item(static_cast<int>(i), q, qtoks, qjoined, false);
            if (s > 0) scored.push_back({static_cast<int>(i), s, MatchKind::Substring, false});
        }
    }

    // Aynı ad + kategori tekrarını tekilleştir (farklı konum korunur:
    // koordinat 5 ondalık basamağa göre ayrışır).
    std::sort(scored.begin(), scored.end(), [&](const PlaceHit& a, const PlaceHit& b) {
        if (a.score != b.score) return a.score > b.score;
        if (a.index == b.index) return false;
        return items_[static_cast<std::size_t>(a.index)].name <
               items_[static_cast<std::size_t>(b.index)].name;
    });
    hits.reserve(std::min(limit, scored.size()));
    for (const PlaceHit& h : scored) {
        if (hits.size() >= limit) break;
        hits.push_back(h);
    }
    return hits;
}

std::string PlaceIndex::suggest(const std::string& query) const {
    const std::string q = normalize_key(query);
    if (q.size() < 4) return {};
    auto hits = search(query, PlaceFilter::All, 3);
    if (hits.empty()) return {};
    if (hits.front().score >= kStrongMatch) return {};   // güçlü eşleşme: öneri gerekmez
    return items_[static_cast<std::size_t>(hits.front().index)].name;
}

} // namespace rotaist::places
