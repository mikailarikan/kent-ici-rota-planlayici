// ============================================================================
// RotaİST — ds/sorting.hpp
// Üç sıralama algoritması — elle yazılmış, şablon, karşılaştırıcı destekli.
//
// 1) QUICKSORT  : median-of-three pivot + küçük parçada insertion sort.
//    Kullanım: alternatif rotaları maliyete göre, toplu sonuçları süreye göre.
//    Ortalama O(n log n), en kötü O(n²) — pivot seçimiyle pratikte bastırılır.
//    Daha küçük parça özyinelemeli, büyük parça döngüyle → stack O(log n).
//
// 2) MERGESORT  : KARARLI (eşit anahtarlarda göreli sıra korunur).
//    Kullanım: durakları (ilçe, isim), hatları (tür, isim) listeleme —
//    kararlılık burada gerçek bir gereksinim. O(n log n), ek uzay O(n).
//
// 3) HEAPSORT   : yerinde, O(1) ek uzay, O(n log n) garantili.
//    Kullanım: benchmark karşılaştırması + "en yoğun segmentler" raporu.
// ============================================================================
#pragma once
#include "dynamic_array.hpp"
#include <functional>
#include <utility>

namespace rotaist::ds {

// --- Insertion sort (quicksort'un küçük parça tabanı) -----------------------
template <class T, class Cmp = std::less<T>>
void insertion_sort(DynamicArray<T>& a, std::size_t lo, std::size_t hi, Cmp cmp = Cmp{}) {
    for (std::size_t i = lo + 1; i <= hi; ++i) {
        T v = std::move(a[i]);
        std::size_t j = i;
        while (j > lo && cmp(v, a[j - 1])) { a[j] = std::move(a[j - 1]); --j; }
        a[j] = std::move(v);
    }
}

// --- Quicksort ---------------------------------------------------------------
namespace detail {
template <class T, class Cmp>
void quick_rec(DynamicArray<T>& a, std::size_t lo, std::size_t hi, Cmp& cmp) {
    while (hi > lo + 16) {
        // median-of-three: lo, mid, hi sıralanır; pivot = ortanca
        std::size_t mid = lo + (hi - lo) / 2;
        if (cmp(a[mid], a[lo])) std::swap(a[mid], a[lo]);
        if (cmp(a[hi], a[mid]))  std::swap(a[hi], a[mid]);
        if (cmp(a[mid], a[lo]))  std::swap(a[mid], a[lo]);
        T pivot = a[mid];
        // Hoare bölümlemesi
        std::size_t i = lo, j = hi;
        for (;;) {
            while (cmp(a[i], pivot)) ++i;
            while (cmp(pivot, a[j])) --j;
            if (i >= j) break;
            std::swap(a[i], a[j]);
            ++i; --j;
        }
        if (j - lo < hi - (j + 1)) { quick_rec(a, lo, j, cmp); lo = j + 1; }
        else                       { quick_rec(a, j + 1, hi, cmp); hi = j; }
    }
    insertion_sort(a, lo, hi, cmp);
}
} // namespace detail

template <class T, class Cmp = std::less<T>>
void quicksort(DynamicArray<T>& a, Cmp cmp = Cmp{}) {
    if (a.size() < 2) return;
    detail::quick_rec(a, 0, a.size() - 1, cmp);
}

// --- Mergesort (kararlı) ------------------------------------------------------
namespace detail {
template <class T, class Cmp>
void merge_rec(DynamicArray<T>& a, DynamicArray<T>& tmp, std::size_t lo, std::size_t hi, Cmp& cmp) {
    if (hi - lo <= 1) return;
    std::size_t mid = lo + (hi - lo) / 2;
    merge_rec(a, tmp, lo, mid, cmp);
    merge_rec(a, tmp, mid, hi, cmp);
    std::size_t i = lo, j = mid, k = lo;
    while (i < mid && j < hi) {
        // Eşitlikte SOLDAN al → kararlılık.
        if (!cmp(a[j], a[i])) tmp[k++] = a[i++];
        else                  tmp[k++] = a[j++];
    }
    while (i < mid) tmp[k++] = a[i++];
    while (j < hi)  tmp[k++] = a[j++];
    for (std::size_t t = lo; t < hi; ++t) a[t] = std::move(tmp[t]);
}
} // namespace detail

template <class T, class Cmp = std::less<T>>
void mergesort(DynamicArray<T>& a, Cmp cmp = Cmp{}) {
    if (a.size() < 2) return;
    DynamicArray<T> tmp(a.size());
    detail::merge_rec(a, tmp, 0, a.size(), cmp);
}

// --- Heapsort (yerinde) -------------------------------------------------------
namespace detail {
template <class T, class Cmp>
void sift_down_max(DynamicArray<T>& a, std::size_t i, std::size_t n, Cmp& cmp) {
    for (;;) {
        std::size_t l = 2 * i + 1, r = l + 1, best = i;
        if (l < n && cmp(a[best], a[l])) best = l;
        if (r < n && cmp(a[best], a[r])) best = r;
        if (best == i) break;
        std::swap(a[i], a[best]);
        i = best;
    }
}
} // namespace detail

template <class T, class Cmp = std::less<T>>
void heapsort(DynamicArray<T>& a, Cmp cmp = Cmp{}) {
    std::size_t n = a.size();
    if (n < 2) return;
    for (std::size_t i = n / 2; i-- > 0;) detail::sift_down_max(a, i, n, cmp);
    for (std::size_t end = n - 1; end > 0; --end) {
        std::swap(a[0], a[end]);
        detail::sift_down_max(a, 0, end, cmp);
    }
}

} // namespace rotaist::ds
