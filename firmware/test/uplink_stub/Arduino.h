// SPDX-License-Identifier: GPL-3.0-only
#pragma once
#include <cstdarg>
#include <cstdint>
#include <cstdio>
#include <cstring>
// A clock that the test sets, and a console whose lines are only formatted.
extern uint64_t testMicros;
inline uint32_t millis() { return uint32_t(testMicros / 1000); }
struct TestConsole {
    char line[512];
    void println(const char *) {}
#ifdef __GNUC__
    __attribute__((format(printf, 2, 3)))
#endif
    void printf(const char *format, ...) {
        va_list args;
        va_start(args, format);
        vsnprintf(line, sizeof(line), format, args);
        va_end(args);
    }
};
static TestConsole Serial;
// Missing in some C libraries.
inline size_t testStrnlen(const char *s, size_t n) {
    size_t i = 0;
    while (i < n && s[i]) ++i;
    return i;
}
inline size_t testStrlcpy(char *to, const char *from, size_t n) {
    snprintf(to, n, "%s", from);
    return strlen(from);
}
#define strnlen testStrnlen
#define strlcpy testStrlcpy
