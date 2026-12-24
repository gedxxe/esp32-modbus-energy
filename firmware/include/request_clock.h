// SPDX-License-Identifier: GPL-3.0-only
#pragma once
#include <cstddef>
#include <cstdint>
#include <cstdio>

namespace fort { namespace iot {

// Time marks of one HTTPS request, taken where the TLS library reads and writes
// its socket. The HTTP client limits each socket operation, not their sum: a
// server that sends one byte every few seconds would keep the task for hours.
struct RequestClock {
    // Longer than an honest request in which every step needs nearly its own
    // limit: name 14 s, connect 6 s, handshake 2 x 6 s and 2 s of arithmetic,
    // request 6 s, first byte 6 s, rest of the answer 6 s: 52 s.
    static constexpr uint32_t LIMIT_MS = 60000;

    uint64_t start = 0;     // before the name is resolved
    uint64_t connected = 0; // the first byte of the handshake leaves
    uint64_t secured = 0;   // the handshake is complete
    uint64_t written = 0;   // the last byte of the request has left
    uint64_t answered = 0;  // the first byte of the answer is read
    uint64_t end = 0;
    bool stopped = false;   // the limit ended this request

    void begin(uint64_t now) { *this = RequestClock{}; start = now; }
    // Asked before every read and write. False: the operation must fail.
    bool mayGoOn(uint64_t now) {
        if (now - start < LIMIT_MS) return true;
        stopped = true;
        return false;
    }
    void writing(uint64_t now) { if (!connected) connected = now; }
    void wrote(uint64_t now) { if (secured && !answered) written = now; }
    void handshakeDone(uint64_t now) { secured = now; }
    void reading(uint64_t now) { if (written && !answered) answered = now; }
    void finish(uint64_t now) { end = now; }

    // Seconds from the start until the request was written, rounded. The time of
    // the website belongs to this moment and not to the one before the handshake.
    uint32_t writtenAfterSeconds() const { return written > start ? uint32_t((written - start + 500) / 1000) : 0; }

    // "connect 420, TLS 1380, request 12, answer 498 ms". The last part of a
    // request that failed is the step in which it ended.
    size_t text(char *out, size_t size) const {
        struct { const char *name; uint64_t from, to; } const steps[] = {
            {"connect", start, connected}, {"TLS", connected, secured},
            {"request", secured, written}, {"answer", written, end}};
        size_t used = 0;
        for (const auto &s : steps) {
            const bool last = !s.to || s.to == end;
            const int n = snprintf(out + used, size - used, "%s%s %lu", used ? ", " : "", s.name,
                                   (unsigned long)((last ? end : s.to) - s.from));
            if (n < 0 || size_t(n) >= size - used) break;
            used += size_t(n);
            if (last) break;
        }
        return used;
    }
};

}} // namespace fort::iot
