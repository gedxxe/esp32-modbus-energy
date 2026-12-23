// SPDX-License-Identifier: GPL-3.0-only
#pragma once
#include <cstdint>

// One admission point for the large temporary users of internal RAM: an HTTPS
// session, a dashboard request that builds JSON or parses certificates, and a
// Wi-Fi scan. The limits are sums of the parts named here. docs/REFERENCE.md
// holds the inventory behind each part and says how each number was obtained.
namespace fort { namespace heap {

// Left free after the largest admitted user, for tasks that cannot ask first:
// the Wi-Fi driver may hold all 12 dynamic RX buffers of about 1.6 KB, and the
// web server needs one 4 KB block to parse a request.
constexpr uint32_t WIFI_RX_BURST = 12 * 1600, WEB_PARSE_BLOCK = 4096;
constexpr uint32_t RESERVE = WIFI_RX_BURST + WEB_PARSE_BLOCK;
// Peak heap of one HTTPS session with the pinned Mbed TLS dynamic buffers:
// handshake with an RSA-4096 leaf and intermediate, TLS context and HTTP client.
constexpr uint32_t PRIVATE_CA_SESSION = 27 * 1024;
constexpr uint32_t PRIVATE_CA_FREE = PRIVATE_CA_SESSION + RESERVE;
// The free limit protects the other tasks. The block limit only avoids useless
// attempts: a session that does not fit ends with an allocation error and
// everything is released. This block takes one full 16 KB record, and an
// RSA-4096 chain then also completes in a fragmented heap. The allocator
// reports the largest block rounded down to its size class, less 12 bytes.
constexpr uint32_t PRIVATE_CA_BLOCK = 17 * 1024 - 12;
// The public bundle path keeps its established limits.
constexpr uint32_t PUBLIC_CA_SESSION = 37 * 1024;
constexpr uint32_t PUBLIC_CA_BLOCK = 28672, PUBLIC_CA_FREE = 53248;
// JSON pool, response headers and lwIP send segments of one dashboard request.
constexpr uint32_t WEB_PEAK = 16 * 1024, WEB_BLOCK = 24 * 512 - 12;
// A page also needs free heap: its peak, the parse block of the next request
// and 4 KB of margin, because the Arduino web server allocates with new.
constexpr uint32_t WEB_FREE = WEB_PEAK + WEB_PARSE_BLOCK + 4096;
// Last resort of a private-CA station that was refused for a long time: one
// attempt per interval with a smaller reserve, never next to a page or a scan.
// A session with a short answer needs at most 4,770 bytes in one piece, and a
// failed attempt is harmless while the free limit holds.
constexpr uint32_t RESCUE_FREE = 40960, RESCUE_BLOCK = 20 * 256 - 12;
constexpr uint32_t RESCUE_AFTER_MS = 10UL * 60000UL, RESCUE_INTERVAL_MS = 60000UL;

struct Room { uint32_t free, largest; };

constexpr uint32_t tlsSession(bool privateCa) { return privateCa ? PRIVATE_CA_SESSION : PUBLIC_CA_SESSION; }
constexpr uint32_t tlsFree(bool privateCa) { return privateCa ? PRIVATE_CA_FREE : PUBLIC_CA_FREE; }
constexpr uint32_t tlsBlock(bool privateCa) { return privateCa ? PRIVATE_CA_BLOCK : PUBLIC_CA_BLOCK; }

inline bool tlsFits(Room room, bool privateCa, bool rescue = false) {
    if (rescue && privateCa) return room.free >= RESCUE_FREE && room.largest >= RESCUE_BLOCK;
    return room.free >= tlsFree(privateCa) && room.largest >= tlsBlock(privateCa);
}

// Go: started and must be ended. Wait: another large user is active, ask again
// shortly. LowHeap: waiting for that user cannot help, defer the work.
enum class Admission : uint8_t { Go, Wait, LowHeap };

// Not thread safe: the caller holds a critical section. Two users overlap only
// when the heap covers both peaks and the reserve. When both wait, the side
// that was not served last goes first. `alone` never lets them overlap: with
// PEAP the access point can start a login of about 28 KB at any time.
class Ledger {
public:
    Admission beginTls(Room room, bool privateCa, bool scanning, bool rescue = false, bool alone = false) {
        if (tls_) return Admission::Wait;
        const bool together = !rescue && !alone && bothFit(room.free, privateCa);
        if (scanning) { // no session can start, so it must not hold back a page
            tlsWaiting_ = false;
            return Admission::Wait;
        }
        if (!together && (web_ || (webWaiting_ && !webLast_))) {
            tlsWaiting_ = true;
            return Admission::Wait;
        }
        tlsWaiting_ = false;
        if (!tlsFits(room, privateCa, rescue)) return Admission::LowHeap;
        tls_ = true;
        webLast_ = false;
        together_ = together;
        return Admission::Go;
    }
    void cancelTls() { tlsWaiting_ = false; } // gave up waiting
    void endTls() { tls_ = false; }

    Admission beginWeb(Room room) {
        if (web_) return Admission::Go; // one HTTP task, released after each request
        const bool small = room.largest < WEB_BLOCK || room.free < WEB_FREE;
        if (tls_ ? !together_ || small : tlsWaiting_ && webLast_) {
            webWaiting_ = true;
            return Admission::Wait;
        }
        webWaiting_ = false;
        if (small) return Admission::LowHeap;
        web_ = webLast_ = true;
        return Admission::Go;
    }
    void cancelWeb() { webWaiting_ = false; }
    void endWeb() { web_ = false; }
    bool tlsActive() const { return tls_; }
    bool webActive() const { return web_; }

private:
    static bool bothFit(uint32_t free, bool privateCa) {
        return free >= tlsSession(privateCa) + WEB_PEAK + RESERVE;
    }
    bool tls_ = false, web_ = false, tlsWaiting_ = false, webWaiting_ = false;
    bool webLast_ = false, together_ = false;
};

// Decides when a refused station may use the smaller reserve.
class Rescue {
public:
    bool due(uint64_t now) const {
        return refused_ && now - since_ >= RESCUE_AFTER_MS && (!tried_ || now - last_ >= RESCUE_INTERVAL_MS);
    }
    // The station lives on the smaller reserve until a normal admission.
    bool active(uint64_t now) const { return refused_ && now - since_ >= RESCUE_AFTER_MS; }
    void refused(uint64_t now) { if (!refused_) { refused_ = true; since_ = now; } }
    void attempted(uint64_t now) { tried_ = true; last_ = now; }
    void normal() { *this = Rescue{}; } // admitted with the full reserve
private:
    bool refused_ = false, tried_ = false;
    uint64_t since_ = 0, last_ = 0;
};

// Heap around one class of request, kept for the periodic serial line.
// `lowest` is the least free heap during the last one and 0 when it could not
// be observed; `least` is the smallest observed value since boot.
struct Footprint {
    uint32_t count = 0, lowest = 0, least = 0;
    uint32_t mainLowest = 0, mainLeast = 0; // main RAM alone
    Room before{0, 0}, after{0, 0};
    bool mainSeen = false;
    void add(Room start, Room end, uint32_t minimum, uint32_t mainMinimum = 0) {
        ++count;
        before = start;
        after = end;
        lowest = minimum;
        if (minimum && (!least || minimum < least)) least = minimum;
        mainLowest = mainMinimum;
        if (minimum && (!mainSeen || mainMinimum < mainLeast)) mainLeast = mainMinimum;
        mainSeen = mainSeen || minimum != 0;
    }
};

}} // namespace fort::heap
