// ============================================================================
// RotaİST — ds/queue.hpp
// Queue (FIFO) — HALKA TAMPON (ring buffer), elle yazılmış.
//
// NEDEN HALKA TAMPON? Dizi başından silmek O(n) kaydırma gerektirir; halka
// tamponda head/tail indeksleri modüler ilerler, silme O(1) olur.
//
// PROJEDEKİ GERÇEK KULLANIMLAR:
//  1) BFS cephesi (hat grafında en az aktarma, durak grafında en az durak).
//  2) BatchProcessor: requests.json'daki sorgular FIFO sırayla işlenir.
//
// enqueue/dequeue/front: O(1) amortized (büyümede O(n) yeniden yerleşim).
// Uzay: O(n). Boş kuyruktan dequeue/front -> std::underflow_error.
// ============================================================================
#pragma once
#include <cstddef>
#include <stdexcept>
#include <utility>
#include <new>

namespace rotaist::ds {

template <class T>
class Queue {
public:
    Queue() = default;
    ~Queue() { destroy(); }

    Queue(const Queue& other) {
        reserve(other.count_);
        for (std::size_t i = 0; i < other.count_; ++i) {
            std::size_t idx = (other.head_ + i) % other.cap_;
            new (buf_ + i) T(other.buf_[idx]);
        }
        head_ = 0; tail_ = other.count_; count_ = other.count_;
    }
    Queue& operator=(const Queue& other) {
        if (this != &other) { Queue tmp(other); swap(tmp); }
        return *this;
    }
    Queue(Queue&& other) noexcept { swap(other); }
    Queue& operator=(Queue&& other) noexcept { if (this != &other) { destroy(); swap(other); } return *this; }

    void enqueue(const T& v) { ensure(); new (buf_ + tail_) T(v); advance_tail(); }
    void enqueue(T&& v)      { ensure(); new (buf_ + tail_) T(std::move(v)); advance_tail(); }

    T dequeue() {
        if (count_ == 0) throw std::underflow_error("Queue boş: dequeue yapılamaz");
        T v = std::move(buf_[head_]);
        buf_[head_].~T();
        head_ = (head_ + 1) % cap_;
        --count_;
        return v;
    }
    T& front() {
        if (count_ == 0) throw std::underflow_error("Queue boş: front yapılamaz");
        return buf_[head_];
    }
    const T& front() const {
        if (count_ == 0) throw std::underflow_error("Queue boş: front yapılamaz");
        return buf_[head_];
    }
    bool empty() const { return count_ == 0; }
    std::size_t size() const { return count_; }

private:
    void swap(Queue& o) {
        std::swap(buf_, o.buf_); std::swap(cap_, o.cap_);
        std::swap(head_, o.head_); std::swap(tail_, o.tail_); std::swap(count_, o.count_);
    }
    void ensure() {
        if (count_ < cap_) return;
        std::size_t nc = cap_ ? cap_ * 2 : 8;
        T* nb = static_cast<T*>(::operator new(nc * sizeof(T)));
        for (std::size_t i = 0; i < count_; ++i) {
            std::size_t idx = (head_ + i) % cap_;
            new (nb + i) T(std::move(buf_[idx]));
            buf_[idx].~T();
        }
        ::operator delete(buf_);
        buf_ = nb; cap_ = nc; head_ = 0; tail_ = count_;
    }
    void advance_tail() { tail_ = (tail_ + 1) % cap_; ++count_; }
    void reserve(std::size_t n) {
        if (n == 0) return;
        std::size_t nc = 8; while (nc < n) nc *= 2;
        buf_ = static_cast<T*>(::operator new(nc * sizeof(T)));
        cap_ = nc;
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
