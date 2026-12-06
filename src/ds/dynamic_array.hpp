// ============================================================================
// RotaİST — ds/dynamic_array.hpp
// Dinamik Dizi (std::vector'ün elle yazılmış karşılığı).
//
// NEDEN ELLE? Dersin amacı veri yapılarını anlamak; çekirdekte hazır container
// kullanmıyoruz. Projedeki her liste (adjacency list, sefer dizileri, sonuçlar)
// bu dizi üzerinde durur.
//
// İÇ YAPI: bitişik bellek bloğu; kapasite dolunca 2 katına çıkar (amortized O(1)).
// push_back : amortized O(1)   — kapasite yeterse O(1), taşmada O(n) kopya
// operator[]: O(1)
// pop_back  : O(1)
// Uzay      : O(n) (kapasite <= 2n)
// ============================================================================
#pragma once
#include <cstddef>
#include <stdexcept>
#include <utility>
#include <initializer_list>

namespace rotaist::ds {

template <class T>
class DynamicArray {
public:
    DynamicArray() = default;
    explicit DynamicArray(std::size_t n, const T& value = T{}) { resize(n, value); }

    DynamicArray(std::initializer_list<T> init) {
        reserve(init.size());
        for (const T& v : init) push_back(v);
    }

    // Derin kopya — sahiplik bizde, sığ kopya çift silmeye yol açardı.
    DynamicArray(const DynamicArray& other) {
        reserve(other.size_);
        for (std::size_t i = 0; i < other.size_; ++i) new (data_ + i) T(other.data_[i]);
        size_ = other.size_;
    }
    DynamicArray& operator=(const DynamicArray& other) {
        if (this != &other) {
            clear();
            reserve(other.size_);
            for (std::size_t i = 0; i < other.size_; ++i) new (data_ + i) T(other.data_[i]);
            size_ = other.size_;
        }
        return *this;
    }
    DynamicArray(DynamicArray&& other) noexcept
        : data_(other.data_), size_(other.size_), cap_(other.cap_) {
        other.data_ = nullptr; other.size_ = other.cap_ = 0;
    }
    DynamicArray& operator=(DynamicArray&& other) noexcept {
        if (this != &other) {
            destroy();
            data_ = other.data_; size_ = other.size_; cap_ = other.cap_;
            other.data_ = nullptr; other.size_ = other.cap_ = 0;
        }
        return *this;
    }
    ~DynamicArray() { destroy(); }

    void push_back(const T& v) { ensure_cap(size_ + 1); new (data_ + size_) T(v); ++size_; }
    void push_back(T&& v)      { ensure_cap(size_ + 1); new (data_ + size_) T(std::move(v)); ++size_; }

    template <class... Args>
    T& emplace_back(Args&&... args) {
        ensure_cap(size_ + 1);
        new (data_ + size_) T(std::forward<Args>(args)...);
        return data_[size_++];
    }

    void pop_back() {
        if (size_ == 0) throw std::underflow_error("DynamicArray boş: pop_back");
        --size_;
        data_[size_].~T();
    }

    void resize(std::size_t n, const T& value = T{}) {
        while (size_ > n) pop_back();
        while (size_ < n) push_back(value);
    }

    void reserve(std::size_t n) {
        if (n <= cap_) return;
        std::size_t nc = cap_ ? cap_ : 4;
        while (nc < n) nc *= 2;
        T* nd = static_cast<T*>(::operator new(nc * sizeof(T)));
        for (std::size_t i = 0; i < size_; ++i) {
            new (nd + i) T(std::move(data_[i]));
            data_[i].~T();
        }
        ::operator delete(data_);
        data_ = nd; cap_ = nc;
    }

    void clear() { while (size_) pop_back(); }

    T& operator[](std::size_t i)             { check(i); return data_[i]; }
    const T& operator[](std::size_t i) const { check(i); return data_[i]; }
    T& front()             { check(0); return data_[0]; }
    const T& front() const { check(0); return data_[0]; }
    T& back()              { check(size_ - 1); return data_[size_ - 1]; }
    const T& back() const  { check(size_ - 1); return data_[size_ - 1]; }

    std::size_t size() const { return size_; }
    std::size_t capacity() const { return cap_; }
    bool empty() const { return size_ == 0; }

    T* begin() { return data_; }
    T* end()   { return data_ + size_; }
    const T* begin() const { return data_; }
    const T* end()   const { return data_ + size_; }

private:
    void check(std::size_t i) const {
        if (i >= size_) throw std::out_of_range("DynamicArray: indeks sınır dışı");
    }
    void ensure_cap(std::size_t need) { if (need > cap_) reserve(need); }
    void destroy() {
        for (std::size_t i = 0; i < size_; ++i) data_[i].~T();
        ::operator delete(data_);
        data_ = nullptr; size_ = cap_ = 0;
    }
    T* data_ = nullptr;
    std::size_t size_ = 0, cap_ = 0;
};

} // namespace rotaist::ds
