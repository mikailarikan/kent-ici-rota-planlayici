// ============================================================================
// RotaİST — ds/trie.hpp
// Trie (önek ağacı) — elle yazılmış, arena tabanlı (düğüm dizisi).
//
// İÇ YAPI: her düğüm 36 çocuk (a-z + 0-9) indeksini tutar; -1 = çocuk yok.
// Düğümler tek DynamicArray'de (arena) → pointer takibi yok, cache dostu.
// Anahtarlar katlanmış (fold_tr) ve harf/rakam dışı karakterlerden arındırılmış
// ("Laleli-İstanbul Üni." → "laleliistanbuluni"): yazarken öneri boşluk/nokta
// fark etmeden çalışır.
//
// PROJEDEKİ GERÇEK KULLANIM: GUI arama kutusu + CLI durak arama — yazarken
// öneri. Kullanım sayacı (record_usage) ile "kişisel popülerlik": sık seçilen
// durak önerilerde öne çıkar.
//
// insert/find: O(L) · suggestions: O(alt ağaç + k log k) · Uzay: O(toplam harf).
// ============================================================================
#pragma once
#include "dynamic_array.hpp"
#include "sorting.hpp"
#include "../core/types.hpp"
#include <string>

namespace rotaist::ds {

// Önek ağacı anahtarı: katla + yalnız harf/rakam bırak.
inline std::string trie_key(const std::string& s) {
    std::string f = fold_tr(s), out;
    for (char c : f)
        if ((c >= 'a' && c <= 'z') || (c >= '0' && c <= '9')) out += c;
    return out;
}

class Trie {
    static constexpr int kAlpha = 36;
    struct Node {
        int child[kAlpha];
        int value = -1;          // terminal düğümde değer (durak indeksi)
        int count = 0;           // kullanım/popülerlik sayacı
        Node() { for (int i = 0; i < kAlpha; ++i) child[i] = -1; }
    };
    static int char_slot(char c) {
        if (c >= 'a' && c <= 'z') return c - 'a';
        if (c >= '0' && c <= '9') return 26 + (c - '0');
        return -1;
    }

public:
    struct Suggestion {
        int value;               // durak indeksi
        int count;               // popülerlik
        std::string key;         // katlanmış anahtar (eşitlikte alfabetik sıra)
    };

    Trie() { nodes_.emplace_back(); }   // kök = 0

    void insert(const std::string& raw_key, int value) {
        std::string key = trie_key(raw_key);
        int cur = 0;
        for (char c : key) {
            int s = char_slot(c);
            if (s < 0) continue;
            if (nodes_[cur].child[s] == -1) {
                nodes_[cur].child[s] = static_cast<int>(nodes_.size());
                nodes_.emplace_back();
            }
            cur = nodes_[cur].child[s];
        }
        nodes_[cur].value = value;
    }

    int find(const std::string& raw_key) const {
        int cur = walk(trie_key(raw_key));
        return cur >= 0 ? nodes_[cur].value : -1;
    }

    // Sorgu seçildiğinde çağrılır → öneri sıralamasında öne çıkar.
    void record_usage(const std::string& raw_key) {
        int cur = walk(trie_key(raw_key));
        if (cur >= 0 && nodes_[cur].value >= 0) ++nodes_[cur].count;
    }

    // Önek altındaki en popüler k öneri (eşitlikte alfabetik).
    DynamicArray<Suggestion> suggestions(const std::string& raw_prefix, std::size_t k) const {
        DynamicArray<Suggestion> out;
        std::string prefix = trie_key(raw_prefix);
        int cur = walk(prefix);
        if (cur < 0) return out;
        std::string acc = prefix;
        collect(cur, acc, out);
        quicksort(out, [](const Suggestion& a, const Suggestion& b) {
            if (a.count != b.count) return a.count > b.count;
            return a.key < b.key;
        });
        while (out.size() > k) out.pop_back();
        return out;
    }

    std::size_t node_count() const { return nodes_.size(); }

private:
    int walk(const std::string& key) const {
        int cur = 0;
        for (char c : key) {
            int s = char_slot(c);
            if (s < 0) continue;
            cur = nodes_[cur].child[s];
            if (cur < 0) return -1;
        }
        return cur;
    }
    void collect(int cur, std::string& acc, DynamicArray<Suggestion>& out) const {
        const Node& n = nodes_[cur];
        if (n.value >= 0) out.push_back(Suggestion{n.value, n.count, acc});
        for (int s = 0; s < kAlpha; ++s) {
            if (n.child[s] < 0) continue;
            char c = s < 26 ? static_cast<char>('a' + s) : static_cast<char>('0' + s - 26);
            acc.push_back(c);
            collect(n.child[s], acc, out);
            acc.pop_back();
        }
    }
    DynamicArray<Node> nodes_;
};

} // namespace rotaist::ds
