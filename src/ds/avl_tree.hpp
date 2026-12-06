// ============================================================================
// RotaİST — ds/avl_tree.hpp
// AVL Ağacı (kendinden dengeli ikili arama ağacı) — elle yazılmış.
//
// İNVAZYANT: her düğümde |yükseklik(sol) - yükseklik(sağ)| <= 1 ve BST düzeni
// (sol < düğüm < sağ). Ekleme/silme sonrası bozulan denge, 4 rotasyonla onarılır:
//   LL (sağa tek), RR (sola tek), LR (sola+sağa çift), RL (sağa+sola çift).
//
// PROJEDEKİ GERÇEK KULLANIM: StopIndex — durak isim indeksi.
//  * find        : isimle durak bulma            O(log n)
//  * in_order    : alfabetik durak listesi       O(n)
//  * range(a,b)  : "A–M arası duraklar" sorgusu  O(log n + k)
//  * insert      : yükleme + benzersizlik denetimi
//
// insert/find/remove: O(log n) GARANTİ (dengeli) · Uzay: O(n).
// ============================================================================
#pragma once
#include <cstddef>
#include <functional>
#include <stdexcept>
#include <utility>
#include <algorithm>

namespace rotaist::ds {

template <class K, class V, class Cmp = std::less<K>>
class AvlTree {
    struct Node {
        K key; V value;
        int height = 1;
        Node* left = nullptr;
        Node* right = nullptr;
        Node(const K& k, const V& v) : key(k), value(v) {}
    };

public:
    AvlTree() = default;
    explicit AvlTree(Cmp cmp) : cmp_(cmp) {}
    ~AvlTree() { destroy(root_); }

    AvlTree(const AvlTree& o) : root_(clone(o.root_)), size_(o.size_), cmp_(o.cmp_) {}
    AvlTree& operator=(const AvlTree& o) {
        if (this != &o) { destroy(root_); cmp_ = o.cmp_; size_ = o.size_; root_ = clone(o.root_); }
        return *this;
    }
    AvlTree(AvlTree&& o) noexcept : root_(o.root_), size_(o.size_), cmp_(std::move(o.cmp_)) {
        o.root_ = nullptr; o.size_ = 0;
    }
    AvlTree& operator=(AvlTree&& o) noexcept {
        if (this != &o) { destroy(root_); root_ = o.root_; size_ = o.size_; cmp_ = std::move(o.cmp_); o.root_ = nullptr; o.size_ = 0; }
        return *this;
    }

    // Ekler; anahtar varsa değeri günceller. Dönüş: true = yeni anahtar.
    bool insert(const K& key, const V& value) {
        bool added = false;
        root_ = insert_rec(root_, key, value, added);
        if (added) ++size_;
        return added;
    }

    V* find(const K& key) {
        Node* n = root_;
        while (n) {
            if (cmp_(key, n->key)) n = n->left;
            else if (cmp_(n->key, key)) n = n->right;
            else return &n->value;
        }
        return nullptr;
    }
    const V* find(const K& key) const { return const_cast<AvlTree*>(this)->find(key); }
    bool contains(const K& key) const { return find(key) != nullptr; }

    bool remove(const K& key) {
        bool removed = false;
        root_ = remove_rec(root_, key, removed);
        if (removed) --size_;
        return removed;
    }

    std::size_t size() const { return size_; }
    bool empty() const { return size_ == 0; }
    int height() const { return h(root_); }
    void clear() { destroy(root_); root_ = nullptr; size_ = 0; }

    // Sıralı gezinme: f(key, value) — alfabetik listeleme burada.
    template <class F> void in_order(F&& f) const { in_order_rec(root_, f); }

    // [lo, hi] aralığı: budanmış gezinme O(log n + k).
    template <class F> void range(const K& lo, const K& hi, F&& f) const { range_rec(root_, lo, hi, f); }

    // Test desteği: BST düzeni + balance + yükseklik tutarlılığı.
    bool verify() const {
        const K* prev = nullptr;
        return verify_rec(root_, prev);
    }

private:
    static int h(const Node* n) { return n ? n->height : 0; }
    static void update(Node* n) { n->height = 1 + std::max(h(n->left), h(n->right)); }
    static int balance(const Node* n) { return n ? h(n->left) - h(n->right) : 0; }

    // LL durumu: sağa tek rotasyon.
    static Node* rotate_right(Node* y) {
        Node* x = y->left; Node* t = x->right;
        x->right = y; y->left = t;
        update(y); update(x);
        return x;
    }
    // RR durumu: sola tek rotasyon.
    static Node* rotate_left(Node* x) {
        Node* y = x->right; Node* t = y->left;
        y->left = x; x->right = t;
        update(x); update(y);
        return y;
    }
    static Node* rebalance(Node* n) {
        update(n);
        int b = balance(n);
        if (b > 1) {                                  // sol ağır
            if (balance(n->left) < 0)                 // LR: önce sola
                n->left = rotate_left(n->left);
            return rotate_right(n);                   // LL
        }
        if (b < -1) {                                 // sağ ağır
            if (balance(n->right) > 0)                // RL: önce sağa
                n->right = rotate_right(n->right);
            return rotate_left(n);                    // RR
        }
        return n;
    }

    Node* insert_rec(Node* n, const K& key, const V& value, bool& added) {
        if (!n) { added = true; return new Node(key, value); }
        if (cmp_(key, n->key))      n->left  = insert_rec(n->left, key, value, added);
        else if (cmp_(n->key, key)) n->right = insert_rec(n->right, key, value, added);
        else { n->value = value; return n; }          // güncelleme
        return rebalance(n);
    }

    static Node* min_node(Node* n) { while (n->left) n = n->left; return n; }

    Node* remove_rec(Node* n, const K& key, bool& removed) {
        if (!n) return nullptr;
        if (cmp_(key, n->key))      n->left  = remove_rec(n->left, key, removed);
        else if (cmp_(n->key, key)) n->right = remove_rec(n->right, key, removed);
        else {
            removed = true;
            if (!n->left || !n->right) {              // 0 veya 1 çocuk
                Node* child = n->left ? n->left : n->right;
                delete n;
                return child;                         // rotasyon gerekmez (yükseklik düşüşü üstte)
            }
            Node* succ = min_node(n->right);          // 2 çocuk: in-order successor
            n->key = succ->key; n->value = succ->value;
            bool dummy = false;
            n->right = remove_rec(n->right, succ->key, dummy);
        }
        return rebalance(n);
    }

    template <class F> static void in_order_rec(const Node* n, F& f) {
        if (!n) return;
        in_order_rec(n->left, f);
        f(n->key, n->value);
        in_order_rec(n->right, f);
    }
    template <class F> void range_rec(const Node* n, const K& lo, const K& hi, F& f) const {
        if (!n) return;
        if (cmp_(lo, n->key)) range_rec(n->left, lo, hi, f);
        if (!cmp_(n->key, lo) && !cmp_(hi, n->key)) f(n->key, n->value);
        if (cmp_(n->key, hi)) range_rec(n->right, lo, hi, f);
    }

    static Node* clone(const Node* n) {
        if (!n) return nullptr;
        Node* c = new Node(n->key, n->value);
        c->height = n->height;
        c->left = clone(n->left); c->right = clone(n->right);
        return c;
    }
    static void destroy(Node* n) {
        if (!n) return;
        destroy(n->left); destroy(n->right);
        delete n;
    }

    bool verify_rec(const Node* n, const K*& prev) const {
        if (!n) return true;
        if (!verify_rec(n->left, prev)) return false;
        if (prev && !cmp_(*prev, n->key)) return false;   // sıkı artan düzen
        prev = &n->key;
        if (n->height != 1 + std::max(h(n->left), h(n->right))) return false;
        if (std::abs(balance(n)) > 1) return false;
        return verify_rec(n->right, prev);
    }

    Node* root_ = nullptr;
    std::size_t size_ = 0;
    Cmp cmp_{};
};

} // namespace rotaist::ds
