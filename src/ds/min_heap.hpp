// ============================================================================
// RotaİST — ds/min_heap.hpp
// İkili Min-Heap (öncelik kuyruğu) — dizi tabanlı, elle yazılmış.
//
// İÇ YAPI: tam ikili ağaç dizide saklanır. i düğümünün çocukları 2i+1, 2i+2;
// ebeveyni (i-1)/2. İNVAZYANT: her ebeveyn <= çocukları (Cmp'ye göre).
//
// PROJEDEKİ GERÇEK KULLANIMLAR:
//  1) Dijkstra'nın öncelik kuyruğu: en düşük maliyetli durum önce açılır.
//     Decrease-key yerine TEMBEL SİLME: aynı düğüm için daha iyi maliyet
//     bulunduğunda yeni kayıt push edilir; pop'ta bayat kayıt atlanır.
//     Bu, elde yazımı sadeleştirir; asimptotik karmaşıklık değişmez.
//  2) Heapsort ve "en yoğun N segment" raporları (sift_down yeniden kullanılır).
//
// push/pop: O(log n) · top: O(1) · build (Floyd): O(n) · Uzay: O(n).
// ============================================================================
#pragma once
#include "dynamic_array.hpp"
#include <functional>
#include <stdexcept>
#include <utility>

namespace rotaist::ds {

template <class T, class Cmp = std::less<T>>
class MinHeap {
public:
    MinHeap() = default;
    explicit MinHeap(Cmp cmp) : cmp_(cmp) {}

    // Floyd yöntemi: sondan başa sift_down → O(n) heap kurulumu.
    explicit MinHeap(const DynamicArray<T>& items, Cmp cmp = Cmp{}) : a_(items), cmp_(cmp) {
        for (std::size_t i = a_.size() / 2; i-- > 0;) sift_down(i);
    }

    void push(const T& v) { a_.push_back(v); sift_up(a_.size() - 1); }
    void push(T&& v)      { a_.push_back(std::move(v)); sift_up(a_.size() - 1); }

    T pop() {
        if (a_.empty()) throw std::underflow_error("MinHeap boş: pop yapılamaz");
        T top = std::move(a_[0]);
        a_[0] = std::move(a_.back());
        a_.pop_back();
        if (!a_.empty()) sift_down(0);
        return top;
    }
    const T& top() const {
        if (a_.empty()) throw std::underflow_error("MinHeap boş: top yapılamaz");
        return a_[0];
    }
    bool empty() const { return a_.empty(); }
    std::size_t size() const { return a_.size(); }
    void clear() { a_.clear(); }

    // Test desteği: heap invazyantını doğrula (ebeveyn <= çocuklar).
    bool verify() const {
        for (std::size_t i = 1; i < a_.size(); ++i)
            if (cmp_(a_[i], a_[(i - 1) / 2])) return false;
        return true;
    }

private:
    void sift_up(std::size_t i) {
        while (i > 0) {
            std::size_t p = (i - 1) / 2;
            if (!cmp_(a_[i], a_[p])) break;
            std::swap(a_[i], a_[p]);
            i = p;
        }
    }
    void sift_down(std::size_t i) {
        std::size_t n = a_.size();
        for (;;) {
            std::size_t l = 2 * i + 1, r = l + 1, best = i;
            if (l < n && cmp_(a_[l], a_[best])) best = l;
            if (r < n && cmp_(a_[r], a_[best])) best = r;
            if (best == i) break;
            std::swap(a_[i], a_[best]);
            i = best;
        }
    }
    DynamicArray<T> a_;
    Cmp cmp_{};
};

} // namespace rotaist::ds
