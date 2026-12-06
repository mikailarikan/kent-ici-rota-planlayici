// ============================================================================
// RotaİST — ds/binary_search.hpp
// İkili arama — elle yazılmış, sıralı DynamicArray üzerinde çalışır.
//
// PROJEDEKİ GERÇEK KULLANIMLAR:
//  1) SONRAKİ SEFER: hatın sıralı sefer dizisinde lower_bound(varış_saati)
//     → "08:15'ten sonra ilk M2 seferi hangisi?" O(log D).
//  2) Durak id -> indeks: sıralı id dizisinde tam eşleşme araması.
//
// lower_bound: ilk >= value konumu (yoksa size). find: tam eşleşme ya da -1.
// Karmaşıklık: O(log n). Ön koşul: dizi cmp'ye göre sıralı.
// ============================================================================
#pragma once
#include "dynamic_array.hpp"
#include <functional>

namespace rotaist::ds {

template <class T, class Cmp = std::less<T>>
std::size_t lower_bound(const DynamicArray<T>& a, const T& value, Cmp cmp = Cmp{}) {
    std::size_t lo = 0, hi = a.size();
    while (lo < hi) {
        std::size_t mid = lo + (hi - lo) / 2;
        if (cmp(a[mid], value)) lo = mid + 1;
        else hi = mid;
    }
    return lo;
}

template <class T, class Cmp = std::less<T>>
std::size_t upper_bound(const DynamicArray<T>& a, const T& value, Cmp cmp = Cmp{}) {
    std::size_t lo = 0, hi = a.size();
    while (lo < hi) {
        std::size_t mid = lo + (hi - lo) / 2;
        if (cmp(value, a[mid])) hi = mid;
        else lo = mid + 1;
    }
    return lo;
}

// Tam eşleşme indeksi; bulunamazsa -1.
template <class T, class Cmp = std::less<T>>
long long find_index(const DynamicArray<T>& a, const T& value, Cmp cmp = Cmp{}) {
    std::size_t i = lower_bound(a, value, cmp);
    if (i < a.size() && !cmp(value, a[i]) && !cmp(a[i], value)) return static_cast<long long>(i);
    return -1;
}

} // namespace rotaist::ds
