// ============================================================================
// RotaİST — service/search.hpp
// StopSearchService: GUI ve CLI'nın ORTAK durak arama servisi.
//
// Katmanlar (puan azalan sırayla):
//   1) Tam ad eşleşmesi            (normalize edilmiş tam ad)
//   2) Tam alternatif ad eşleşmesi  (Stop::aliases)
//   3) Ad öneki                    (Trie — Network::name_trie, gerçek kullanım)
//   4) Kelime öneki                (AVL token indeksi — adın ortasından arama)
//   5) Alt dize                    (ad içinde geçer)
//   6) İlçe eşleşmesi              (AVL ilçe-token indeksi)
//   7) Hat eşleşmesi               (hat kodu / ulaşım türü tokenları)
//   8) Bulanık eşleşme             (Levenshtein, sorgu uzunluğuna göre sınırlı)
//
// Normalizasyon (normalize_key): fold_tr (Türkçe I/İ/ı/i dahil) + noktalama
// boşluğa + çoklu boşluk tekilleştirme. Görüntülenen ad ASLA değişmez;
// yalnız arama anahtarları normalize edilir.
//
// Popülerlik (Trie kullanım sayacı) yalnız aynı puandaki sonuçlar arasında
// sıralama kırar; daha güçlü bir eşleşmenin önüne GEÇEMEZ.
// ============================================================================
#pragma once
#include "../model/network.hpp"
#include "../ds/dynamic_array.hpp"
#include "../ds/hash_map.hpp"
#include "../ds/avl_tree.hpp"
#include <string>

namespace rotaist {

// Sorguyu arama anahtarına çevirir: "Laleli-İstanbul Üni." -> "laleli istanbul uni".
// Karmaşıklık: O(L).
std::string normalize_key(const std::string& s);

// Normalize edilmiş anahtarı kelimelere böler.
ds::DynamicArray<std::string> tokenize(const std::string& normalized);

// Levenshtein mesafesi; max_dist aşılırsa -1 döner (erken çıkış).
// Karmaşıklık: O(|a|·|b|), erken çıkışla pratikte çok daha az.
int edit_distance(const std::string& a, const std::string& b, int max_dist);

enum class MatchKind {
    ExactName,    // tam durak adı
    ExactAlias,   // tam alternatif ad
    NamePrefix,   // ad öneki (Trie)
    TokenPrefix,  // kelime öneki (adın ortası dahil)
    Substring,    // ad içinde geçer
    District,     // ilçe
    Line,         // hat kodu / türü
    Fuzzy         // yazım hatası toleransı
};

inline const char* match_kind_name(MatchKind k) {
    switch (k) {
        case MatchKind::ExactName:   return "tam eşleşme";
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

struct SearchHit {
    int stop = -1;                 // durak indeksi (Network::stops)
    int score = 0;                 // eşleşme gücü (yüksek = iyi)
    MatchKind kind = MatchKind::Substring;
    int usage = 0;                 // Trie popülerliği (yalnız eşit puanda kırar)
};

enum class ResolveKind { Exact, Ambiguous, NotFound };

struct ResolveResult {
    ResolveKind kind = ResolveKind::NotFound;
    int stop = -1;                          // Exact ise kanonik durak indeksi
    ds::DynamicArray<SearchHit> hits;       // Ambiguous/NotFound ise sıralı öneriler
};

// "Kadıköy · Kadıköy · M4, V1" — CLI liste ve GUI kartı için ortak özet.
std::string describe_stop(const Network& net, int stop);

class StopSearchService {
public:
    explicit StopSearchService(const Network& net);

    // Sıralı öneriler (en fazla `limit`). Boş sorgu → boş sonuç.
    ds::DynamicArray<SearchHit> search(const std::string& query, std::size_t limit = 10) const;

    // Tek güvenilir çözüm: tam ad / tam alias / sayısal id tekil eşleşirse Exact.
    // Birden çok aday varsa Ambiguous (kullanıcı seçmeli), yoksa NotFound.
    ResolveResult resolve(const std::string& query) const;

    // resolve() == Exact ise indeks, değilse -1.
    int resolve_exact(const std::string& query) const {
        ResolveResult r = resolve(query);
        return r.kind == ResolveKind::Exact ? r.stop : -1;
    }

private:
    const Network& net_;
    ds::HashMap<std::string, ds::DynamicArray<int>, ds::StringHash> exact_;   // tam ad -> duraklar
    ds::HashMap<std::string, ds::DynamicArray<int>, ds::StringHash> alias_;   // tam alias -> duraklar
    ds::AvlTree<std::string, ds::DynamicArray<int>> tokens_;                  // ad tokenı -> duraklar
    ds::AvlTree<std::string, ds::DynamicArray<int>> district_tokens_;         // ilçe tokenı -> duraklar
    ds::AvlTree<std::string, ds::DynamicArray<int>> line_tokens_;             // hat kodu/türü -> duraklar
    ds::DynamicArray<std::string> name_norm_;                                 // durak -> normalize ad
    ds::DynamicArray<std::string> name_joined_;                               // durak -> boşluksuz ad (fuzzy)
    ds::DynamicArray<ds::DynamicArray<std::string>> stop_tokens_;             // durak -> ad tokenları
};

} // namespace rotaist
