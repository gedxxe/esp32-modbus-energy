// SPDX-License-Identifier: GPL-3.0-only
// The time marks and the upper limit of one HTTPS request. The loops of the HTTP
// and TLS libraries are modelled: each operation has its own limit of 6 s and
// starts again after every byte.
#include "request_clock.h"
#include <cstdlib>
#include <cstring>
#include <iostream>
#include <random>
static unsigned checks = 0;
#define CHECK(x) do { ++checks; if (!(x)) { std::cerr << "FAIL request clock line " << __LINE__ << ": " << #x << "\n"; std::exit(1); } } while (0)
using fort::iot::RequestClock;

constexpr uint32_t OPERATION_MS = 6000;
struct Server {
    uint64_t name, connect, compute;   // ms
    unsigned handshakeReads, answerReads;
    uint64_t read, write;              // ms for one operation; more than the limit fails
};
uint64_t now;
bool operation(uint64_t ms) { now += ms < OPERATION_MS ? ms : OPERATION_MS; return ms < OPERATION_MS; }
bool receive(RequestClock &c, uint64_t ms) {
    // select() waits first, then the wrapped read: like esp_transport_read().
    if (!operation(ms)) return false;
    if (!c.mayGoOn(now)) return false;
    c.reading(now);
    return true;
}
bool send(RequestClock &c, uint64_t ms) {
    if (!c.mayGoOn(now)) return false;
    c.writing(now);
    if (!operation(ms)) return false;
    c.wrote(now);
    return true;
}
bool play(RequestClock &c, const Server &s) {
    c.begin(now);
    bool ok = [&] {
        now += s.name;
        if (!operation(s.connect) || !send(c, s.write)) return false;
        for (unsigned i = 0; i < s.handshakeReads; ++i) if (!receive(c, s.read)) return false;
        now += s.compute;
        c.handshakeDone(now);
        if (!send(c, s.write)) return false; // headers
        if (!send(c, s.write)) return false; // body
        for (unsigned i = 0; i < s.answerReads; ++i) if (!receive(c, s.read)) return false;
        return true;
    }();
    c.finish(now);
    return ok;
}
int main() {
    RequestClock c;
    char text[96];
    now = 0x1FFFFF000ull; // far behind the range of 32 bits
    const uint64_t at = now;
    CHECK(play(c, {20, 400, 300, 3, 1, 350, 6}));
    c.text(text, sizeof(text));
    CHECK(!strcmp(text, "connect 420, TLS 1356, request 12, answer 350"));
    CHECK(c.written == at + 420 + 1356 + 12 && c.writtenAfterSeconds() == 2 && !c.stopped);

    // One byte every 5.9 s, first in the handshake, then in the answer: the task is
    // free after the limit and at most one more operation. Without it: 4 hours.
    for (bool handshake : {true, false}) {
        const uint64_t begun = now;
        CHECK(!play(c, {20, 400, 300, handshake ? 2400u : 3u, handshake ? 1u : 2400u, handshake ? 5900u : 5900u, 6}));
        CHECK(c.stopped && now - begun >= RequestClock::LIMIT_MS && now - begun <= RequestClock::LIMIT_MS + OPERATION_MS);
        c.text(text, sizeof(text));
        CHECK(strstr(text, handshake ? "TLS" : "answer") && !strstr(text, handshake ? "request" : "nothing"));
    }
    // Silence ends by the limit of the operation, as before.
    CHECK(!play(c, {20, 400, 300, 3, 1, 9000, 6}) && !c.stopped);
    CHECK(!play(c, {20, 9000, 300, 3, 1, 10, 6}) && !c.stopped);
    c.text(text, sizeof(text));
    CHECK(!strcmp(text, "connect 6020"));

    // Every honest request passes: each step stays under its own limit, and the
    // waits are the round trips of a handshake and of one short answer.
    std::mt19937 random(1);
    for (unsigned i = 0; i < 200000; ++i) {
        const auto pick = [&](uint64_t top) { return uint64_t(random() % (top + 1)); };
        const Server s{pick(14000), pick(5999), pick(2000), 2, 2, pick(5999), pick(1900)};
        CHECK(play(c, s) && !c.stopped);
        CHECK(c.start <= c.connected && c.connected <= c.secured && c.secured <= c.written && c.written <= c.answered && c.answered <= c.end);
        CHECK(c.text(text, sizeof(text)) < sizeof(text));
    }
    // A buffer that is too small is never overrun.
    for (size_t size = 1; size < sizeof(text); ++size) {
        memset(text, '#', sizeof(text));
        c.text(text, size);
        for (size_t i = size; i < sizeof(text); ++i) CHECK(text[i] == '#');
    }
    std::cout << "PASS " << checks << " assertions: time marks and upper limit of one HTTPS request\n";
}
