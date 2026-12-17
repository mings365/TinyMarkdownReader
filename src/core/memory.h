#pragma once
#include "types.h"

// Forward declaration of string and memory functions
extern "C" {
    void* memcpy(void* dest, const void* src, size_t count);
    void* memset(void* dest, int ch, size_t count);
    int memcmp(const void* buf1, const void* buf2, size_t count);
    size_t strlen(const char* str);
    size_t wcslen(const wchar_t* str);
    int wcscmp(const wchar_t* s1, const wchar_t* s2);
}

void* operator new(size_t size);
void operator delete(void* ptr) noexcept;
void operator delete(void* ptr, size_t) noexcept;
