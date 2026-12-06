// ============================================================================
// RotaİST — ds/stack.hpp
// Stack (LIFO) — dinamik dizi tabanlı, elle yazılmış.
//
// PROJEDEKİ GERÇEK KULLANIMLAR:
//  1) NetworkEditor'da UNDO ve REDO için iki ayrı stack (komut deseni).
//  2) Rota geri kurulumu: parent zinciri hedeften kaynağa doğrudur; stack'e
//     atılıp pop edilince kaynak→hedef sırası elde edilir.
//
// push/pop/top: O(1) (push amortized). Uzay: O(n).
// Boş stack'ten pop/top -> std::underflow_error (sessiz hata yok).
// ============================================================================
#pragma once
#include "dynamic_array.hpp"
#include <stdexcept>

namespace rotaist::ds {

template <class T>
class Stack {
public:
    void push(const T& v) { a_.push_back(v); }
    void push(T&& v)      { a_.push_back(std::move(v)); }

    T pop() {
        if (a_.empty()) throw std::underflow_error("Stack boş: pop yapılamaz");
        T v = std::move(a_.back());
        a_.pop_back();
        return v;
    }
    T& top() {
        if (a_.empty()) throw std::underflow_error("Stack boş: top yapılamaz");
        return a_.back();
    }
    const T& top() const {
        if (a_.empty()) throw std::underflow_error("Stack boş: top yapılamaz");
        return a_.back();
    }
    bool empty() const { return a_.empty(); }
    std::size_t size() const { return a_.size(); }
    void clear() { a_.clear(); }

private:
    DynamicArray<T> a_;
};

} // namespace rotaist::ds
