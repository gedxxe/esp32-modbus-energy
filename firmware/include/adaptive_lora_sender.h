// SPDX-License-Identifier: GPL-3.0-only
#pragma once
// Core-1 delivery policy for the Adaptive-LoRa client (pure C++11, native-tested).
// One record is in flight at a time. A durable record (power checkpoint or gas
// hourly) is re-offered with the same bytes until the link reports ACCEPTED,
// and only then may the caller advance its cursor; it is never skipped because
// of a transport outcome. Telemetry is a snapshot: it is offered once and
// dropped on any outcome other than ACCEPTED.
#include "adaptive_lora_store.h"
#include "lora_app_payload.h"
#include <atomic>
#include <stdint.h>
#include <string.h>

namespace fort { namespace adaptive {

constexpr uint32_t RETRY_MS = 15000;          // re-offer after MISSING, UNKNOWN or INACTIVE
constexpr uint8_t NOT_ADMITTED_LIMIT = 3;     // consecutive refusals that stop delivery
constexpr uint32_t CURSOR_RETRY_MS = 2000;    // re-attempt a failed cursor write

enum : uint8_t {
    RESULT_ACCEPTED = 1, RESULT_MISSING = 2, RESULT_UNKNOWN = 3, RESULT_NOT_ADMITTED = 4,
    RESULT_INACTIVE = 5, RESULT_TOO_LARGE = 6
};

// Core 0 owns publication and expiry. Core 1 keeps the flash buffer pinned
// until it returns, even if core 0 has resumed after a timeout.
class AirtimeHandoff {
 public:
    enum Phase : uint8_t { IDLE, REQUESTED, WRITING, VERIFIED, FAILED, EXPIRED, UNCLAIMED };
    static constexpr uint32_t CLAIM_US = 250000, TOTAL_US = 750000;

    void request(uint64_t now) {
        started_ = now;
        phase_.store(REQUESTED);
    }
    bool claim(uint64_t now) {
        Phase expected = REQUESTED;
        if (!phase_.compare_exchange_strong(expected, WRITING)) return false;
        if (now < started_ + CLAIM_US) return true;
        finish(false, now);
        return false;
    }
    void finish(bool verified, uint64_t now) {
        Phase expected = WRITING;
        if (!phase_.compare_exchange_strong(expected, verified && now - started_ < TOTAL_US ? VERIFIED : FAILED) &&
            expected == EXPIRED)
            phase_.store(IDLE); // expired; the worker already discarded the lease
    }
    Phase poll(uint64_t now) {
        Phase current = phase_.load();
        if (current == REQUESTED && now - started_ >= CLAIM_US) {
            if (phase_.compare_exchange_strong(current, IDLE)) return UNCLAIMED;
        }
        if (current == WRITING && now - started_ >= TOTAL_US) {
            if (phase_.compare_exchange_strong(current, EXPIRED)) return EXPIRED;
        }
        if (current == VERIFIED || current == FAILED) phase_.store(IDLE);
        return current == EXPIRED ? IDLE : current;
    }
    bool available() const { return phase_.load() == IDLE; }

 private:
    std::atomic<Phase> phase_{IDLE};
    uint64_t started_ = 0;
};
enum : uint8_t { KIND_DURABLE = 0, KIND_TELEMETRY = 1 };
enum SenderEvent : uint8_t { EVENT_NONE = 0, EVENT_SAVE_CURSOR = 1, EVENT_TELEMETRY_SENT = 2 };
enum StopReason : uint8_t { STOP_NONE = 0, STOP_NOT_ADMITTED = 1, STOP_TOO_LARGE = 2 };

struct Pending {
    bool active = false, waiting = false, retryArmed = false, saving = false;
    uint32_t id = 0, retryAt = 0;
    uint8_t kind = KIND_DURABLE, stream = 0, index = 0, length = 0;
    uint32_t day = 0;
    uint8_t bytes[lora_app::MAX_BYTES] = {};
};

inline bool reached(uint32_t now, uint32_t deadline) { return int32_t(now - deadline) >= 0; }

class Sender {
 public:
    Pending pending{};
    uint32_t nextId = 1;
    uint8_t notAdmittedStreak = 0, stop = STOP_NONE, lastResult = 0;
    uint32_t offered = 0, accepted = 0, retried = 0, droppedTelemetry = 0;

    bool idle() const { return !pending.active; }

    // An outstanding snapshot must never block an archive during a long
    // beacon outage. The radio task finishes any already committed turn.
    bool canSelect() const { return !stop && (idle() || pending.kind == KIND_TELEMETRY); }
    bool begin(uint8_t kind, uint8_t stream, uint32_t day, uint8_t index,
               const uint8_t *bytes, size_t length) {
        if (!canSelect() || !bytes || !length || length > lora_app::MAX_BYTES) return false;
        if (pending.active) ++droppedTelemetry;
        Pending p;
        p.active = true; p.kind = kind; p.stream = stream; p.day = day; p.index = index;
        p.length = uint8_t(length);
        memcpy(p.bytes, bytes, length);
        p.id = takeId();
        pending = p;
        return true;
    }

    bool readyToOffer(uint32_t now) const {
        return pending.active && !pending.waiting && !pending.saving && !stop &&
               (!pending.retryArmed || reached(now, pending.retryAt));
    }
    // Call after the offer was handed to core 0.
    void offeredNow() { pending.waiting = true; pending.retryArmed = false; ++offered; }

    SenderEvent onResult(uint32_t id, uint8_t outcome, uint32_t now) {
        if (!pending.active || !pending.waiting || id != pending.id) return EVENT_NONE; // stale
        pending.waiting = false;
        lastResult = outcome;
        if (outcome != RESULT_NOT_ADMITTED) notAdmittedStreak = 0;
        if (outcome == RESULT_ACCEPTED) {
            notAdmittedStreak = 0; ++accepted;
            if (pending.kind == KIND_DURABLE) { pending.saving = true; return EVENT_SAVE_CURSOR; }
            pending = Pending{};
            return EVENT_TELEMETRY_SENT;
        }
        if (outcome == RESULT_TOO_LARGE) { stop = STOP_TOO_LARGE; return EVENT_NONE; }
        if (outcome == RESULT_NOT_ADMITTED && ++notAdmittedStreak >= NOT_ADMITTED_LIMIT) {
            stop = STOP_NOT_ADMITTED; return EVENT_NONE;
        }
        if (pending.kind == KIND_TELEMETRY) { pending = Pending{}; ++droppedTelemetry; return EVENT_NONE; }
        // Same bytes, new offer ID, so a late result for the old ID is ignored.
        pending.id = takeId(); pending.retryArmed = true; pending.retryAt = now + RETRY_MS; ++retried;
        return EVENT_NONE;
    }

    // The caller wrote and verified the cursor for the accepted durable record.
    void cursorSaved() { if (pending.saving) pending = Pending{}; }
    bool cursorSaveDue(uint32_t now) const {
        return pending.saving && (!pending.retryArmed || reached(now, pending.retryAt));
    }
    void cursorSaveFailed(uint32_t now) {
        if (!pending.saving) return;
        pending.retryArmed = true; pending.retryAt = now + CURSOR_RETRY_MS;
    }
    // A meter mode or credential change abandons an unaccepted record. Its cursor
    // was not advanced, so the record is offered again later from storage.
    void abandon() {
        if (!pending.saving) {
            pending = Pending{};
            notAdmittedStreak = 0;
        }
    }

 private:
    uint32_t takeId() { uint32_t id = nextId++; if (!nextId) nextId = 1; return id ? id : takeId(); }
};

enum class Transport : uint8_t { None, Https, LoRa };

inline Transport preferredTransport(bool wifiUp, bool websiteReady, bool loraSynced) {
    if (wifiUp && websiteReady) return Transport::Https;
    return loraSynced ? Transport::LoRa : Transport::None;
}

// A new fallback period can send a fresh snapshot immediately. Durable
// records keep their own cursors and may be sent on either path.
inline bool loraTelemetryEnabled(uint8_t policy, Transport preferred, bool loraSynced) {
    return loraSynced && (policy == TELEMETRY_ALWAYS ||
        (policy == TELEMETRY_WHEN_HTTPS_OFFLINE && preferred == Transport::LoRa));
}

// Alternating transports. Without PSRAM the Heltec V3 cannot hold the
// Adaptive-LoRa runtime and a TLS session together (bench 2026-12-16: 22 KB
// free, 12-17 KB largest block with LoRa and the Guest station; TLS needs
// about 36 KB contiguous). One path runs per boot; a controlled restart moves
// to the other one after the active path has failed for TRANSPORT_FAIL_MS,
// never earlier than TRANSPORT_DWELL_MS after boot. Durable records keep a
// cursor per path and the website removes duplicates.
constexpr uint32_t TRANSPORT_DWELL_MS = 10UL * 60000UL, TRANSPORT_FAIL_MS = 10UL * 60000UL;
inline bool leaveLoRa(uint32_t uptimeMs, uint32_t beaconLostMs, bool stationOnline, bool websiteConfigured) {
    return websiteConfigured && stationOnline && uptimeMs >= TRANSPORT_DWELL_MS && beaconLostMs >= TRANSPORT_FAIL_MS;
}
inline bool leaveWifi(uint32_t uptimeMs, uint32_t websiteLostMs, bool loraConfigured) {
    return loraConfigured && uptimeMs >= TRANSPORT_DWELL_MS && websiteLostMs >= TRANSPORT_FAIL_MS;
}

inline bool recentHttpsSuccess(uint64_t now, uint64_t lastSuccess, bool failed) {
    return !failed && lastSuccess && now >= lastSuccess && now - lastSuccess <= 180000;
}

// Telemetry policy (power mode only).
inline bool telemetryDue(bool enabled, bool liveFresh, uint32_t now,
                         bool everSent, uint32_t lastAttempt, uint16_t minutes) {
    return enabled && liveFresh &&
        (!everSent || uint32_t(now - lastAttempt) >= uint32_t(minutes) * 60000UL);
}

// The LoRa path draws telemetry boot IDs with the top bit set and the HTTPS
// path with it clear, so live_<boot>_<seq> can never be issued on both paths.
inline uint32_t loraBootId(uint32_t random) { return random | 0x80000000UL; }
inline uint32_t httpsBootId(uint32_t random) { random &= 0x7fffffffUL; return random ? random : 1; }

}} // namespace fort::adaptive
