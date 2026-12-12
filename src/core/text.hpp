// ============================================================================
// RotaİST — core/text.hpp
// Ortak arama normalizasyonu: Türkçe katlama, noktalama temizliği, tokenizasyon
// ve sınırlı Levenshtein mesafesi. Hem demo ağı (StopSearchService) hem gerçek
// MVP ağı (TransitGraph) aynı kuralları kullanır.
//
// Görüntülenen adlar ASLA değiştirilmez; yalnız arama anahtarları normalize
// edilir. Bu dosya veri yapısına bağımlı değildir (yalnız DynamicArray).
// ============================================================================
#pragma once
#include "types.hpp"
#include "../ds/dynamic_array.hpp"
#include <algorithm>
#include <cstdlib>

namespace rotaist {

// Eşleşme türü: puanlama katmanları arasında ortak sözlük.
enum class MatchKind {
    ExactName,    // tam durak/istasyon adı
    ExactId,      // tam kalıcı kimlik
    ExactAlias,   // tam alternatif ad
    NamePrefix,   // ad öneki
    TokenPrefix,  // kelime öneki (adın ortası dahil)
    Substring,    // ad içinde geçer
    District,     // ilçe
    Line,         // hat kodu / türü
    Fuzzy         // yazım hatası toleransı
};

inline const char* match_kind_name(MatchKind k) {
    switch (k) {
        case MatchKind::ExactName:   return "tam eşleşme";
        case MatchKind::ExactId:     return "kimlik";
        case MatchKind::ExactAlias:  return "alternatif ad";
        case MatchKind::NamePrefix:  return "ad başlangıcı";
        case MatchKind::TokenPrefix: return "kelime eşleşmesi";
        case MatchKind::Substring:   return "ad içinde";
        case MatchKind::District:    return "ilçe";
        case MatchKind::Line:        return "hat";
        case MatchKind::Fuzzy:       return "yaklaşık";
    }
    return "?";
}

// "Laleli-İstanbul Üni." -> "laleli istanbul uni". O(L).
inline std::string normalize_key(const std::string& s) {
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

// Normalize edilmiş anahtarı kelimelere böler.
inline ds::DynamicArray<std::string> tokenize(const std::string& normalized) {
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

// Levenshtein mesafesi; max_dist aşılırsa -1 döner (erken çıkış).
// O(|a|·|b|) zaman, O(min(|a|,|b|)) uzay.
inline int edit_distance(const std::string& a, const std::string& b, int max_dist) {
    const std::size_t n = a.size(), m = b.size();
    if (n == 0) return static_cast<int>(m) <= max_dist ? static_cast<int>(m) : -1;
    if (m == 0) return static_cast<int>(n) <= max_dist ? static_cast<int>(n) : -1;
    if (std::abs(static_cast<int>(n) - static_cast<int>(m)) > max_dist) return -1;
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

// Damerau-Levenshtein (kısıtlı OSA): komşu harf yer değiştirmesini de 1
// düzenleme sayar. "marmary" -> "marmaray", "istanbl" -> "istanbul" gibi
// yaygın yazım hatalarını yakalar. O(|a|·|b|) zaman, O(|b|) uzay.
inline int damerau_distance(const std::string& a, const std::string& b, int max_dist) {
    const std::size_t n = a.size(), m = b.size();
    if (n == 0) return static_cast<int>(m) <= max_dist ? static_cast<int>(m) : -1;
    if (m == 0) return static_cast<int>(n) <= max_dist ? static_cast<int>(n) : -1;
    if (std::abs(static_cast<int>(n) - static_cast<int>(m)) > max_dist) return -1;
    ds::DynamicArray<int> prevprev(m + 1), prev(m + 1), cur(m + 1);
    for (std::size_t j = 0; j <= m; ++j) prev[j] = static_cast<int>(j);
    for (std::size_t i = 1; i <= n; ++i) {
        cur[0] = static_cast<int>(i);
        int row_min = cur[0];
        for (std::size_t j = 1; j <= m; ++j) {
            const int cost = a[i - 1] == b[j - 1] ? 0 : 1;
            int v = std::min({prev[j] + 1, cur[j - 1] + 1, prev[j - 1] + cost});
            if (i > 1 && j > 1 && a[i - 1] == b[j - 2] && a[i - 2] == b[j - 1])
                v = std::min(v, prevprev[j - 2] + 1);
            cur[j] = v;
            row_min = std::min(row_min, v);
        }
        if (row_min > max_dist) return -1;  // erken çıkış
        std::swap(prevprev, prev);
        std::swap(prev, cur);
    }
    return prev[m] <= max_dist ? prev[m] : -1;
}

} // namespace rotaist
