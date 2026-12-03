#ifndef DYNAMIC_VECTOR_H
#define DYNAMIC_VECTOR_H

#include <algorithm>
#include <cassert>
#include <cstddef>
#include <cstdint>
#include <initializer_list>
#include <memory>
#include <new>
#include <ostream>
#include <stdexcept>
#include <type_traits>
#include <utility>

// A dynamic array with the core interface of std::vector.
//
// Storage is raw memory from ::operator new; elements are constructed in place
// and destroyed individually, so any T works, not only trivially copyable ones.
//
// Exception guarantees:
//   - push_back, emplace_back, reserve, resize, copy assignment: strong. If an
//     exception is thrown, the vector is unchanged. Growth builds the new buffer
//     first and switches to it only when every element is in place; elements are
//     moved only when T's move constructor is noexcept, otherwise copied.
//   - insert and erase in the middle: basic. The vector stays valid.
//   - move construction, move assignment, swap, clear, pop_back: noexcept.
//
// Capacity grows by doubling and never shrinks on its own; shrink_to_fit is the
// only operation that releases memory.
template <class T>
class vector {
public:
    using value_type = T;
    using size_type = std::size_t;
    using difference_type = std::ptrdiff_t;
    using reference = T&;
    using const_reference = const T&;
    using pointer = T*;
    using const_pointer = const T*;
    using iterator = T*;
    using const_iterator = const T*;

    vector() noexcept = default;
    explicit vector(size_type count);
    vector(size_type count, const T& value);
    vector(std::initializer_list<T> init);
    vector(const vector& other);
    vector(vector&& other) noexcept;
    vector& operator=(const vector& other);
    vector& operator=(vector&& other) noexcept;
    ~vector();

    // size and capacity
    size_type size() const noexcept { return size_; }
    size_type capacity() const noexcept { return capacity_; }
    bool empty() const noexcept { return size_ == 0; }
    static constexpr size_type max_size() noexcept { return static_cast<size_type>(PTRDIFF_MAX) / sizeof(T); }
    void reserve(size_type new_capacity);
    void shrink_to_fit();
    void resize(size_type count);
    void resize(size_type count, const T& value);

    // element access
    reference operator[](size_type pos) { assert(pos < size_); return data_[pos]; }
    const_reference operator[](size_type pos) const { assert(pos < size_); return data_[pos]; }
    reference at(size_type pos);
    const_reference at(size_type pos) const;
    reference front() { assert(!empty()); return data_[0]; }
    const_reference front() const { assert(!empty()); return data_[0]; }
    reference back() { assert(!empty()); return data_[size_ - 1]; }
    const_reference back() const { assert(!empty()); return data_[size_ - 1]; }
    pointer data() noexcept { return data_; }
    const_pointer data() const noexcept { return data_; }

    // iterators (begin() == end() for an empty vector)
    iterator begin() noexcept { return data_; }
    const_iterator begin() const noexcept { return data_; }
    const_iterator cbegin() const noexcept { return data_; }
    iterator end() noexcept { return data_ + size_; }
    const_iterator end() const noexcept { return data_ + size_; }
    const_iterator cend() const noexcept { return data_ + size_; }

    // modifiers
    void push_back(const T& value) { emplace_back(value); }
    void push_back(T&& value) { emplace_back(std::move(value)); }
    template <class... Args>
    reference emplace_back(Args&&... args);
    void pop_back() noexcept;
    // Takes the value by value, so inserting an element of the vector itself is safe.
    iterator insert(const_iterator pos, T value);
    iterator erase(const_iterator pos);
    iterator erase(const_iterator first, const_iterator last);
    void clear() noexcept;
    void swap(vector& other) noexcept;

    // Index of value in a vector sorted in ascending order, or -1 if absent.
    difference_type binary_search(const T& value) const;

private:
    T* data_ = nullptr;
    size_type size_ = 0;
    size_type capacity_ = 0;

    static T* allocate(size_type n);
    static void deallocate(T* p) noexcept;
    static void destroy_range(T* first, T* last) noexcept;
    // Constructs [first, last) into out by move if that cannot throw, else by copy.
    // On exception the elements already constructed in out are destroyed and the
    // source is untouched.
    static void relocate(T* first, T* last, T* out);
    size_type grow_capacity(size_type min_capacity) const;
    void adopt(T* new_data, size_type new_size, size_type new_capacity) noexcept;
    template <class... Args>
    reference emplace_back_reallocating(Args&&... args);
};

// construction and assignment

template <class T>
vector<T>::vector(size_type count) : data_(allocate(count)), size_(0), capacity_(count) {
    try {
        std::uninitialized_value_construct_n(data_, count);
    } catch (...) {
        deallocate(data_);
        throw;
    }
    size_ = count;
}

template <class T>
vector<T>::vector(size_type count, const T& value) : data_(allocate(count)), size_(0), capacity_(count) {
    try {
        std::uninitialized_fill_n(data_, count, value);
    } catch (...) {
        deallocate(data_);
        throw;
    }
    size_ = count;
}

template <class T>
vector<T>::vector(std::initializer_list<T> init)
    : data_(allocate(init.size())), size_(0), capacity_(init.size()) {
    try {
        std::uninitialized_copy(init.begin(), init.end(), data_);
    } catch (...) {
        deallocate(data_);
        throw;
    }
    size_ = init.size();
}

template <class T>
vector<T>::vector(const vector& other) : data_(allocate(other.size_)), size_(0), capacity_(other.size_) {
    try {
        std::uninitialized_copy(other.begin(), other.end(), data_);
    } catch (...) {
        deallocate(data_);
        throw;
    }
    size_ = other.size_;
}

template <class T>
vector<T>::vector(vector&& other) noexcept
    : data_(other.data_), size_(other.size_), capacity_(other.capacity_) {
    other.data_ = nullptr;
    other.size_ = 0;
    other.capacity_ = 0;
}

template <class T>
vector<T>& vector<T>::operator=(const vector& other) {
    if (this != &other) {
        vector copy(other);
        swap(copy);
    }
    return *this;
}

template <class T>
vector<T>& vector<T>::operator=(vector&& other) noexcept {
    if (this != &other) {
        destroy_range(data_, data_ + size_);
        deallocate(data_);
        data_ = other.data_;
        size_ = other.size_;
        capacity_ = other.capacity_;
        other.data_ = nullptr;
        other.size_ = 0;
        other.capacity_ = 0;
    }
    return *this;
}

template <class T>
vector<T>::~vector() {
    destroy_range(data_, data_ + size_);
    deallocate(data_);
}

// size and capacity

template <class T>
void vector<T>::reserve(size_type new_capacity) {
    if (new_capacity <= capacity_) {
        return;
    }
    T* new_data = allocate(new_capacity);
    try {
        relocate(data_, data_ + size_, new_data);
    } catch (...) {
        deallocate(new_data);
        throw;
    }
    adopt(new_data, size_, new_capacity);
}

template <class T>
void vector<T>::shrink_to_fit() {
    if (capacity_ == size_) {
        return;
    }
    T* new_data = allocate(size_);
    try {
        relocate(data_, data_ + size_, new_data);
    } catch (...) {
        deallocate(new_data);
        throw;
    }
    adopt(new_data, size_, size_);
}

template <class T>
void vector<T>::resize(size_type count) {
    if (count <= size_) {
        destroy_range(data_ + count, data_ + size_);
        size_ = count;
        return;
    }
    if (count > capacity_) {
        reserve(grow_capacity(count));
    }
    std::uninitialized_value_construct_n(data_ + size_, count - size_);
    size_ = count;
}

template <class T>
void vector<T>::resize(size_type count, const T& value) {
    if (count <= size_) {
        destroy_range(data_ + count, data_ + size_);
        size_ = count;
        return;
    }
    if (count > capacity_) {
        // value may live inside this vector; copy it before the buffer moves.
        T saved(value);
        reserve(grow_capacity(count));
        std::uninitialized_fill_n(data_ + size_, count - size_, saved);
    } else {
        std::uninitialized_fill_n(data_ + size_, count - size_, value);
    }
    size_ = count;
}

// element access

template <class T>
typename vector<T>::reference vector<T>::at(size_type pos) {
    if (pos >= size_) {
        throw std::out_of_range("vector::at: index out of range");
    }
    return data_[pos];
}

template <class T>
typename vector<T>::const_reference vector<T>::at(size_type pos) const {
    if (pos >= size_) {
        throw std::out_of_range("vector::at: index out of range");
    }
    return data_[pos];
}

// modifiers

template <class T>
template <class... Args>
typename vector<T>::reference vector<T>::emplace_back(Args&&... args) {
    if (size_ == capacity_) {
        return emplace_back_reallocating(std::forward<Args>(args)...);
    }
    T* slot = ::new (static_cast<void*>(data_ + size_)) T(std::forward<Args>(args)...);
    ++size_;
    return *slot;
}

// The new element is constructed first, into the new buffer, while the old
// buffer is still intact. So an argument that refers into this vector (for
// example v.push_back(v[0])) is read before anything moves, and a throwing
// constructor leaves the vector unchanged.
template <class T>
template <class... Args>
typename vector<T>::reference vector<T>::emplace_back_reallocating(Args&&... args) {
    const size_type new_capacity = grow_capacity(size_ + 1);
    T* new_data = allocate(new_capacity);
    try {
        ::new (static_cast<void*>(new_data + size_)) T(std::forward<Args>(args)...);
    } catch (...) {
        deallocate(new_data);
        throw;
    }
    try {
        relocate(data_, data_ + size_, new_data);
    } catch (...) {
        new_data[size_].~T();
        deallocate(new_data);
        throw;
    }
    adopt(new_data, size_ + 1, new_capacity);
    return data_[size_ - 1];
}

template <class T>
void vector<T>::pop_back() noexcept {
    assert(!empty());
    --size_;
    data_[size_].~T();
}

template <class T>
typename vector<T>::iterator vector<T>::insert(const_iterator pos, T value) {
    assert(cbegin() <= pos && pos <= cend());
    const size_type index = static_cast<size_type>(pos - cbegin());

    if (size_ == capacity_) {
        const size_type new_capacity = grow_capacity(size_ + 1);
        T* new_data = allocate(new_capacity);
        try {
            ::new (static_cast<void*>(new_data + index)) T(std::move(value));
        } catch (...) {
            deallocate(new_data);
            throw;
        }
        try {
            relocate(data_, data_ + index, new_data);
        } catch (...) {
            new_data[index].~T();
            deallocate(new_data);
            throw;
        }
        try {
            relocate(data_ + index, data_ + size_, new_data + index + 1);
        } catch (...) {
            destroy_range(new_data, new_data + index + 1);
            deallocate(new_data);
            throw;
        }
        adopt(new_data, size_ + 1, new_capacity);
        return data_ + index;
    }

    if (index == size_) {
        ::new (static_cast<void*>(data_ + size_)) T(std::move(value));
        ++size_;
        return data_ + index;
    }

    // Shift [index, size_) one slot to the right: the last element is
    // move-constructed into the uninitialized slot, the rest are move-assigned.
    ::new (static_cast<void*>(data_ + size_)) T(std::move(data_[size_ - 1]));
    ++size_;
    for (size_type i = size_ - 2; i > index; --i) {
        data_[i] = std::move(data_[i - 1]);
    }
    data_[index] = std::move(value);
    return data_ + index;
}

template <class T>
typename vector<T>::iterator vector<T>::erase(const_iterator pos) {
    assert(cbegin() <= pos && pos < cend());
    return erase(pos, pos + 1);
}

template <class T>
typename vector<T>::iterator vector<T>::erase(const_iterator first, const_iterator last) {
    assert(cbegin() <= first && first <= last && last <= cend());
    T* out = data_ + (first - cbegin());
    if (first == last) {
        return out;
    }
    T* new_end = std::move(data_ + (last - cbegin()), data_ + size_, out);
    destroy_range(new_end, data_ + size_);
    size_ = static_cast<size_type>(new_end - data_);
    return out;
}

template <class T>
void vector<T>::clear() noexcept {
    destroy_range(data_, data_ + size_);
    size_ = 0;
}

template <class T>
void vector<T>::swap(vector& other) noexcept {
    std::swap(data_, other.data_);
    std::swap(size_, other.size_);
    std::swap(capacity_, other.capacity_);
}

template <class T>
typename vector<T>::difference_type vector<T>::binary_search(const T& value) const {
    const_iterator it = std::lower_bound(begin(), end(), value);
    if (it != end() && !(value < *it)) {
        return it - begin();
    }
    return -1;
}

// storage helpers

template <class T>
T* vector<T>::allocate(size_type n) {
    if (n == 0) {
        return nullptr;
    }
    if (n > max_size()) {
        throw std::length_error("vector: requested capacity exceeds max_size()");
    }
    if constexpr (alignof(T) > __STDCPP_DEFAULT_NEW_ALIGNMENT__) {
        return static_cast<T*>(::operator new(n * sizeof(T), std::align_val_t{alignof(T)}));
    } else {
        return static_cast<T*>(::operator new(n * sizeof(T)));
    }
}

template <class T>
void vector<T>::deallocate(T* p) noexcept {
    if (p == nullptr) {
        return;
    }
    if constexpr (alignof(T) > __STDCPP_DEFAULT_NEW_ALIGNMENT__) {
        ::operator delete(p, std::align_val_t{alignof(T)});
    } else {
        ::operator delete(p);
    }
}

template <class T>
void vector<T>::destroy_range(T* first, T* last) noexcept {
    std::destroy(first, last);
}

template <class T>
void vector<T>::relocate(T* first, T* last, T* out) {
    T* constructed = out;
    try {
        for (T* it = first; it != last; ++it, ++constructed) {
            ::new (static_cast<void*>(constructed)) T(std::move_if_noexcept(*it));
        }
    } catch (...) {
        destroy_range(out, constructed);
        throw;
    }
}

template <class T>
typename vector<T>::size_type vector<T>::grow_capacity(size_type min_capacity) const {
    if (min_capacity > max_size()) {
        throw std::length_error("vector: requested size exceeds max_size()");
    }
    size_type doubled = capacity_ > max_size() / 2 ? max_size() : capacity_ * 2;
    return std::max<size_type>({1, min_capacity, doubled});
}

template <class T>
void vector<T>::adopt(T* new_data, size_type new_size, size_type new_capacity) noexcept {
    destroy_range(data_, data_ + size_);
    deallocate(data_);
    data_ = new_data;
    size_ = new_size;
    capacity_ = new_capacity;
}

// non-members

template <class T>
void swap(vector<T>& a, vector<T>& b) noexcept {
    a.swap(b);
}

template <class T>
bool operator==(const vector<T>& a, const vector<T>& b) {
    return a.size() == b.size() && std::equal(a.begin(), a.end(), b.begin());
}

template <class T>
bool operator!=(const vector<T>& a, const vector<T>& b) {
    return !(a == b);
}

template <class T>
std::ostream& operator<<(std::ostream& out, const vector<T>& v) {
    for (typename vector<T>::size_type i = 0; i < v.size(); ++i) {
        if (i != 0) {
            out << ' ';
        }
        out << v[i];
    }
    return out;
}

#endif  // DYNAMIC_VECTOR_H
