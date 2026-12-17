#pragma once

#ifndef WIN32_LEAN_AND_MEAN
#define WIN32_LEAN_AND_MEAN
#endif
#ifndef NOMINMAX
#define NOMINMAX
#endif

#include <windows.h>
#include <stdint.h>
#include <stddef.h>

// Freestanding placement new
inline void* operator new(size_t, void* ptr) noexcept { return ptr; }
inline void operator delete(void*, void*) noexcept {}

// Memory allocation helpers backed by GetProcessHeap()
void* MemAlloc(size_t bytes);
void MemFree(void* ptr);
[[noreturn]] void MemoryFailure();

// Source span in UTF-16 code units
struct SourceSpan {
    size_t start = 0;
    size_t end = 0;

    SourceSpan() = default;
    SourceSpan(size_t s, size_t e) : start(s), end(e) {}
};

// Lightweight ComPtr for deterministic COM lifetime
template<typename T>
class ComPtr {
    T* m_ptr = nullptr;
public:
    ComPtr() = default;
    ComPtr(T* ptr) : m_ptr(ptr) {}
    ~ComPtr() { reset(); }
    ComPtr(const ComPtr&) = delete;
    ComPtr& operator=(const ComPtr&) = delete;
    ComPtr(ComPtr&& other) noexcept : m_ptr(other.m_ptr) {
        other.m_ptr = nullptr;
    }
    ComPtr& operator=(ComPtr&& other) noexcept {
        if (this != &other) {
            reset();
            m_ptr = other.m_ptr;
            other.m_ptr = nullptr;
        }
        return *this;
    }

    T* get() const { return m_ptr; }
    T** put() { reset(); return &m_ptr; }
    void** put_void() { return (void**)put(); }
    T* operator->() const { return m_ptr; }
    operator bool() const { return m_ptr != nullptr; }
    void reset() {
        if (m_ptr) {
            m_ptr->Release();
            m_ptr = nullptr;
        }
    }
};

// Lightweight Vector<T>
template<typename T>
class Vector {
    T* m_data = nullptr;
    size_t m_size = 0;
    size_t m_capacity = 0;

public:
    Vector() = default;
    ~Vector() {
        clear();
        if (m_data) MemFree(m_data);
    }
    Vector(const Vector&) = delete;
    Vector& operator=(const Vector&) = delete;

    Vector(Vector&& other) noexcept
        : m_data(other.m_data), m_size(other.m_size), m_capacity(other.m_capacity) {
        other.m_data = nullptr;
        other.m_size = 0;
        other.m_capacity = 0;
    }

    Vector& operator=(Vector&& other) noexcept {
        if (this != &other) {
            clear();
            if (m_data) MemFree(m_data);
            m_data = other.m_data;
            m_size = other.m_size;
            m_capacity = other.m_capacity;
            other.m_data = nullptr;
            other.m_size = 0;
            other.m_capacity = 0;
        }
        return *this;
    }

    size_t size() const { return m_size; }
    bool empty() const { return m_size == 0; }
    T* data() { return m_data; }
    const T* data() const { return m_data; }

    void reserve(size_t newCap) {
        if (newCap <= m_capacity) return;
        if (newCap > (size_t)-1 / sizeof(T)) MemoryFailure();
        T* newData = (T*)MemAlloc(newCap * sizeof(T));
        if (m_data) {
            for (size_t i = 0; i < m_size; ++i) {
                new (&newData[i]) T(static_cast<T&&>(m_data[i]));
                m_data[i].~T();
            }
            MemFree(m_data);
        }
        m_data = newData;
        m_capacity = newCap;
    }

private:
    void ensureSlot(){
        if (m_size == m_capacity) {
            size_t nextCap = (m_capacity == 0) ? 8 : (m_capacity > (size_t)-1 / 2 ? (size_t)-1 : m_capacity * 2);
            reserve(nextCap);
            if (m_size == m_capacity) MemoryFailure();
        }
    }
public:
    void push_back(const T& val) {
        ensureSlot();
        new (&m_data[m_size]) T(val);
        m_size++;
    }

    void push_back(T&& val) {
        ensureSlot();
        new (&m_data[m_size]) T(static_cast<T&&>(val));
        m_size++;
    }

    T& operator[](size_t idx) { return m_data[idx]; }
    const T& operator[](size_t idx) const { return m_data[idx]; }

    void clear() {
        for (size_t i = 0; i < m_size; ++i) {
            m_data[i].~T();
        }
        m_size = 0;
    }

    void resize(size_t newSize) {
        if (newSize < m_size) {
            for (size_t i = newSize; i < m_size; ++i) {
                m_data[i].~T();
            }
            m_size = newSize;
        } else if (newSize > m_size) {
            reserve(newSize);
            for (size_t i = m_size; i < newSize; ++i) {
                new (&m_data[i]) T();
            }
            m_size = newSize;
        }
    }

    T* begin() { return m_data; }
    T* end() { return m_data + m_size; }
    const T* begin() const { return m_data; }
    const T* end() const { return m_data + m_size; }
};

// Non-owning wide string view
struct WStringView {
    const wchar_t* data = nullptr;
    size_t length = 0;

    WStringView() = default;
    WStringView(const wchar_t* s);
    WStringView(const wchar_t* s, size_t len) : data(s), length(len) {}

    bool empty() const { return length == 0; }
    wchar_t operator[](size_t i) const { return data[i]; }

    bool startsWith(const wchar_t* prefix, size_t prefixLen) const;
    bool startsWith(const wchar_t* prefix) const;
    bool endsWith(const wchar_t* suffix, size_t suffixLen) const;
    bool endsWith(const wchar_t* suffix) const;
    WStringView substr(size_t start, size_t count = (size_t)-1) const;
    WStringView trim() const;
};

// Lightweight owned dynamic wide string
class WString {
    wchar_t* m_data = nullptr;
    size_t m_len = 0;
    size_t m_cap = 0;

public:
    WString();
    WString(const wchar_t* s);
    WString(const wchar_t* s, size_t len);
    WString(WStringView sv);
    ~WString();

    WString(const WString& other);
    WString& operator=(const WString& other);
    WString(WString&& other) noexcept;
    WString& operator=(WString&& other) noexcept;

    size_t length() const { return m_len; }
    bool empty() const { return m_len == 0; }
    const wchar_t* c_str() const;
    wchar_t* data() { return m_data; }
    void setLength(size_t len);

    void reserve(size_t newCap);
    void clear();
    void append(const wchar_t* s, size_t count);
    void append(const wchar_t* s);
    void append(wchar_t ch);
    void append(const WString& other);
    void append(WStringView sv);

    wchar_t operator[](size_t i) const { return m_data ? m_data[i] : 0; }
    wchar_t& operator[](size_t i) { return m_data[i]; }

    bool equals(const wchar_t* s) const;
    bool equals(const WString& other) const;
    WStringView view() const { return WStringView(m_data ? m_data : L"", m_len); }
};
