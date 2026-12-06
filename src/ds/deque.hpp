// ============================================================================
// RotaİST — ds/deque.hpp
// Çift uçlu kuyruk (Deque) — halka tampon, elle yazılmış.
//
// NEDEN? 0-1 BFS'de maliyeti 0 olan kenar öne, maliyeti 1 olan kenar arkaya
// eklenir. FIFO Queue bunu yapamaz; Deque iki uçta da O(1) ekleme/çıkarma
// sağlar. Gerçek kullanım: TransitGraph::least_stops (sürüş=1, aktarma=0).
//
// push_front/push_back/pop_front/pop_back/front/back: O(1) amortized.
// Uzay: O(n); kapasite dolunca 2 katına çıkar.
// ============================================================================
#pragma once
#include <cstddef>
#include <stdexcept>
#include <utility>
#include <new>

namespace rotaist::ds {

template <class T>
class Deque {
public:
    Deque() = default;
    ~Deque() { destroy(); }

    Deque(const Deque& other) {
        reserve(other.count_);
        for (std::size_t i = 0; i < other.count_; ++i)
            new (buf_ + i) T(other.at(other.head_ + i));
        head_ = 0; tail_ = other.count_; count_ = other.count_;
    }
    Deque& operator=(const Deque& other) {
        if (this != &other) { Deque tmp(other); swap(tmp); }
        return *this;
    }
    Deque(Deque&& other) noexcept { swap(other); }
    Deque& operator=(Deque&& other) noexcept {
        if (this != &other) { destroy(); swap(other); }
        return *this;
    }

    void push_back(const T& v) { ensure(); new (buf_ + tail_) T(v); tail_ = next(tail_); ++count_; }
    void push_back(T&& v)      { ensure(); new (buf_ + tail_) T(std::move(v)); tail_ = next(tail_); ++count_; }
    void push_front(const T& v) {
        ensure();
        head_ = prev(head_);
        new (buf_ + head_) T(v);
        ++count_;
    }
    void push_front(T&& v) {
        ensure();
        head_ = prev(head_);
        new (buf_ + head_) T(std::move(v));
        ++count_;
    }

    T pop_front() {
        if (count_ == 0) throw std::underflow_error("Deque boş: pop_front");
        T v = std::move(buf_[head_]);
        buf_[head_].~T();
        head_ = next(head_);
        --count_;
        return v;
    }
    T pop_back() {
        if (count_ == 0) throw std::underflow_error("Deque boş: pop_back");
        tail_ = prev(tail_);
        T v = std::move(buf_[tail_]);
        buf_[tail_].~T();
        --count_;
        return v;
    }

    T& front() {
        if (count_ == 0) throw std::underflow_error("Deque boş: front");
        return buf_[head_];
    }
    const T& front() const {
        if (count_ == 0) throw std::underflow_error("Deque boş: front");
        return buf_[head_];
    }
    T& back() {
        if (count_ == 0) throw std::underflow_error("Deque boş: back");
        return buf_[prev(tail_)];
    }
    const T& back() const {
        if (count_ == 0) throw std::underflow_error("Deque boş: back");
        return buf_[prev(tail_)];
    }

    bool empty() const { return count_ == 0; }
    std::size_t size() const { return count_; }
    void clear() {
        while (count_ != 0) pop_front();
        head_ = tail_ = 0;
    }

private:
    std::size_t next(std::size_t i) const { return (i + 1) % cap_; }
    std::size_t prev(std::size_t i) const { return (i + cap_ - 1) % cap_; }
    const T& at(std::size_t i) const { return buf_[i % cap_]; }

    void swap(Deque& o) {
        std::swap(buf_, o.buf_);
        std::swap(cap_, o.cap_);
        std::swap(head_, o.head_);
        std::swap(tail_, o.tail_);
        std::swap(count_, o.count_);
    }
    void ensure() {
        if (count_ < cap_) return;
        reserve(count_ + 1);
    }
    void reserve(std::size_t need) {
        if (need <= cap_) return;
        std::size_t nc = cap_ ? cap_ : 8;
        while (nc < need) nc *= 2;
        T* nb = static_cast<T*>(::operator new(nc * sizeof(T)));
        for (std::size_t i = 0; i < count_; ++i) {
            new (nb + i) T(std::move(buf_[(head_ + i) % cap_]));
            buf_[(head_ + i) % cap_].~T();
        }
        ::operator delete(buf_);
        buf_ = nb; cap_ = nc; head_ = 0; tail_ = count_;
    }
    void destroy() {
        for (std::size_t i = 0; i < count_; ++i) buf_[(head_ + i) % cap_].~T();
        ::operator delete(buf_);
        buf_ = nullptr; cap_ = head_ = tail_ = count_ = 0;
    }

    T* buf_ = nullptr;
    std::size_t cap_ = 0, head_ = 0, tail_ = 0, count_ = 0;
};

} // namespace rotaist::ds
