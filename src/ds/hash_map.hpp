// ============================================================================
// RotaİST — ds/hash_map.hpp
// Hash Tablosu — ayrı zincirleme (separate chaining), elle yazılmış.
//
// İÇ YAPI: kova dizisi; her kova bağlı liste. Çakışmalar zincire eklenir.
// Yük faktörü > 0.75 olunca kova sayısı 2 katına çıkar ve tüm anahtarlar
// yeniden dağıtılır (rehash). String anahtarlar için FNV-1a hash elle yazıldı.
//
// PROJEDEKİ GERÇEK KULLANIM:
//  * katlanmış durak adı -> durak indeksi: O(1) tam eşleşme (AVL'nin sıralı
//    yeteneklerine ek "hızlı yol"; ikisi birlikte StopIndex'i oluşturur)
//  * hat kimliği ("M2", "34") -> hat indeksi
//  * alternatif rota üretiminde kenar ceza katsayıları
//
// insert/find/remove: ortalama O(1), en kötü O(n) (tüm anahtarlar aynı kovada).
// Uzay: O(n).
// ============================================================================
#pragma once
#include "dynamic_array.hpp"
#include <cstddef>
#include <functional>
#include <string>
#include <cstdint>

namespace rotaist::ds {

// FNV-1a: hızlı, dağılımı iyi, elle yazılmış string hash.
struct StringHash {
    std::size_t operator()(const std::string& s) const noexcept {
        uint64_t h = 1469598103934665603ULL;           // offset basis
        for (unsigned char c : s) {
            h ^= c;
            h *= 1099511628211ULL;                     // FNV prime
        }
        return static_cast<std::size_t>(h);
    }
};

template <class K, class V, class Hash = std::hash<K>, class Eq = std::equal_to<K>>
class HashMap {
    struct Node {
        K key; V value; Node* next = nullptr;
        Node(const K& k, const V& v) : key(k), value(v) {}
    };

public:
    HashMap() { buckets_.resize(kInitBuckets, nullptr); }
    ~HashMap() { clear(); }

    HashMap(const HashMap&) = delete;                  // sahiplik basit kalsın
    HashMap& operator=(const HashMap&) = delete;
    HashMap(HashMap&& o) noexcept : buckets_(std::move(o.buckets_)), size_(o.size_), hash_(o.hash_), eq_(o.eq_) { o.size_ = 0; }
    HashMap& operator=(HashMap&& o) noexcept {
        if (this != &o) { clear(); buckets_ = std::move(o.buckets_); size_ = o.size_; hash_ = o.hash_; eq_ = o.eq_; o.size_ = 0; }
        return *this;
    }

    void insert_or_assign(const K& key, const V& value) {
        if ((size_ + 1) * 4 > buckets_.size() * 3) rehash(buckets_.size() * 2);
        std::size_t b = bucket_of(key);
        for (Node* n = buckets_[b]; n; n = n->next) {
            if (eq_(n->key, key)) { n->value = value; return; }
        }
        Node* n = new Node(key, value);
        n->next = buckets_[b];
        buckets_[b] = n;
        ++size_;
    }

    V* find(const K& key) {
        for (Node* n = buckets_[bucket_of(key)]; n; n = n->next)
            if (eq_(n->key, key)) return &n->value;
        return nullptr;
    }
    const V* find(const K& key) const { return const_cast<HashMap*>(this)->find(key); }
    bool contains(const K& key) const { return find(key) != nullptr; }

    bool remove(const K& key) {
        std::size_t b = bucket_of(key);
        Node* prev = nullptr;
        for (Node* n = buckets_[b]; n; prev = n, n = n->next) {
            if (eq_(n->key, key)) {
                if (prev) prev->next = n->next; else buckets_[b] = n->next;
                delete n; --size_;
                return true;
            }
        }
        return false;
    }

    std::size_t size() const { return size_; }
    bool empty() const { return size_ == 0; }
    std::size_t bucket_count() const { return buckets_.size(); }

    void clear() {
        for (std::size_t i = 0; i < buckets_.size(); ++i) {
            Node* n = buckets_[i];
            while (n) { Node* nx = n->next; delete n; n = nx; }
            buckets_[i] = nullptr;
        }
        size_ = 0;
    }

    template <class F> void for_each(F&& f) const {
        for (std::size_t i = 0; i < buckets_.size(); ++i)
            for (Node* n = buckets_[i]; n; n = n->next) f(n->key, n->value);
    }

private:
    static constexpr std::size_t kInitBuckets = 16;
    std::size_t bucket_of(const K& key) const { return hash_(key) % buckets_.size(); }

    void rehash(std::size_t new_count) {
        DynamicArray<Node*> nb(new_count, nullptr);
        for (std::size_t i = 0; i < buckets_.size(); ++i) {
            Node* n = buckets_[i];
            while (n) {
                Node* nx = n->next;
                std::size_t b = hash_(n->key) % new_count;
                n->next = nb[b];
                nb[b] = n;
                n = nx;
            }
        }
        buckets_ = std::move(nb);
    }

    DynamicArray<Node*> buckets_;
    std::size_t size_ = 0;
    Hash hash_{};
    Eq eq_{};
};

} // namespace rotaist::ds
