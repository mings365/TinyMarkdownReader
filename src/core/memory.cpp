#include "memory.h"

[[noreturn]] void MemoryFailure() {
    // Do not silently truncate a document when allocation fails.
    RaiseFailFastException(nullptr, nullptr, 0);
    ExitProcess(ERROR_NOT_ENOUGH_MEMORY);
}

// Memory helpers backed by process heap
void* MemAlloc(size_t bytes) {
    if (bytes == 0) bytes = 1;
    void* result = HeapAlloc(GetProcessHeap(), HEAP_ZERO_MEMORY, bytes);
    if (!result) MemoryFailure();
    return result;
}

void MemFree(void* ptr) {
    if (ptr) {
        HeapFree(GetProcessHeap(), 0, ptr);
    }
}

// Global operator new/delete backed by process heap
void* operator new(size_t size) {
    return MemAlloc(size);
}

void operator delete(void* ptr) noexcept {
    MemFree(ptr);
}

void operator delete(void* ptr, size_t) noexcept {
    MemFree(ptr);
}

// WStringView implementation
WStringView::WStringView(const wchar_t* s) : data(s), length(s ? wcslen(s) : 0) {}

bool WStringView::startsWith(const wchar_t* prefix, size_t prefixLen) const {
    if (prefixLen > length) return false;
    for (size_t i = 0; i < prefixLen; ++i) {
        if (data[i] != prefix[i]) return false;
    }
    return true;
}

bool WStringView::startsWith(const wchar_t* prefix) const {
    return startsWith(prefix, prefix ? wcslen(prefix) : 0);
}

bool WStringView::endsWith(const wchar_t* suffix, size_t suffixLen) const {
    if (suffixLen > length) return false;
    const wchar_t* p = data + (length - suffixLen);
    for (size_t i = 0; i < suffixLen; ++i) {
        if (p[i] != suffix[i]) return false;
    }
    return true;
}

bool WStringView::endsWith(const wchar_t* suffix) const {
    return endsWith(suffix, suffix ? wcslen(suffix) : 0);
}

WStringView WStringView::substr(size_t start, size_t count) const {
    if (start >= length) return WStringView(L"", 0);
    size_t rem = length - start;
    if (count > rem) count = rem;
    return WStringView(data + start, count);
}

WStringView WStringView::trim() const {
    if (length == 0) return *this;
    size_t s = 0;
    while (s < length && (data[s] == L' ' || data[s] == L'\t' || data[s] == L'\r' || data[s] == L'\n')) {
        s++;
    }
    size_t e = length;
    while (e > s && (data[e - 1] == L' ' || data[e - 1] == L'\t' || data[e - 1] == L'\r' || data[e - 1] == L'\n')) {
        e--;
    }
    return WStringView(data + s, e - s);
}

// WString implementation
WString::WString() : m_data(nullptr), m_len(0), m_cap(0) {}

WString::WString(const wchar_t* s) : m_data(nullptr), m_len(0), m_cap(0) {
    if (s) {
        size_t l = wcslen(s);
        append(s, l);
    }
}

WString::WString(const wchar_t* s, size_t len) : m_data(nullptr), m_len(0), m_cap(0) {
    append(s, len);
}

WString::WString(WStringView sv) : m_data(nullptr), m_len(0), m_cap(0) {
    append(sv.data, sv.length);
}

WString::~WString() {
    if (m_data) {
        MemFree(m_data);
        m_data = nullptr;
    }
    m_len = 0;
    m_cap = 0;
}

WString::WString(const WString& other) : m_data(nullptr), m_len(0), m_cap(0) {
    append(other.m_data, other.m_len);
}

WString& WString::operator=(const WString& other) {
    if (this != &other) {
        clear();
        append(other.m_data, other.m_len);
    }
    return *this;
}

WString::WString(WString&& other) noexcept
    : m_data(other.m_data), m_len(other.m_len), m_cap(other.m_cap) {
    other.m_data = nullptr;
    other.m_len = 0;
    other.m_cap = 0;
}

WString& WString::operator=(WString&& other) noexcept {
    if (this != &other) {
        if (m_data) MemFree(m_data);
        m_data = other.m_data;
        m_len = other.m_len;
        m_cap = other.m_cap;
        other.m_data = nullptr;
        other.m_len = 0;
        other.m_cap = 0;
    }
    return *this;
}

const wchar_t* WString::c_str() const {
    return m_data ? m_data : L"";
}

void WString::setLength(size_t len) {
    if (len <= m_cap && m_data) {
        m_len = len;
        m_data[m_len] = L'\0';
    }
}

void WString::reserve(size_t newCap) {
    if (newCap <= m_cap && m_data) return;
    if (newCap >= (size_t)-1 / sizeof(wchar_t) - 1) MemoryFailure();
    size_t allocChars = newCap + 1;
    wchar_t* newData = (wchar_t*)MemAlloc(allocChars * sizeof(wchar_t));
    if (m_data) {
        if (m_len > 0) {
            memcpy(newData, m_data, m_len * sizeof(wchar_t));
        }
        newData[m_len] = L'\0';
        MemFree(m_data);
    } else {
        newData[0] = L'\0';
    }
    m_data = newData;
    m_cap = newCap;
}

void WString::clear() {
    m_len = 0;
    if (m_data) {
        m_data[0] = L'\0';
    }
}

void WString::append(const wchar_t* s, size_t count) {
    if (!s || count == 0) return;
    if (count > (size_t)-1 - m_len - 16) MemoryFailure();
    if (m_len + count > m_cap || !m_data) {
        size_t needed = m_len + count;
        size_t nextCap = (m_cap == 0) ? (needed + 16) : (needed > (size_t)-1 / 2 ? needed : needed * 2);
        reserve(nextCap);
    }
    memcpy(m_data + m_len, s, count * sizeof(wchar_t));
    m_len += count;
    m_data[m_len] = L'\0';
}

void WString::append(const wchar_t* s) {
    if (s) append(s, wcslen(s));
}

void WString::append(wchar_t ch) {
    append(&ch, 1);
}

void WString::append(const WString& other) {
    append(other.m_data, other.m_len);
}

void WString::append(WStringView sv) {
    append(sv.data, sv.length);
}

bool WString::equals(const wchar_t* s) const {
    if (!s) return m_len == 0;
    return wcscmp(c_str(), s) == 0;
}

bool WString::equals(const WString& other) const {
    if (m_len != other.m_len) return false;
    return memcmp(c_str(), other.c_str(), m_len * sizeof(wchar_t)) == 0;
}
