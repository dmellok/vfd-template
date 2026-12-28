#pragma once
#include <cstddef>
struct Print {
    virtual size_t write(uint8_t) = 0;
    size_t print(const char *p) { size_t n = 0; while (*p) n += write(*p++); return n; }
};
