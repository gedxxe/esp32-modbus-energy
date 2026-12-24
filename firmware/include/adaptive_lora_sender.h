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
constexpr uint8_t NOT_ADMITTED_LIMIT = 3;     // consecutive refusals that hold delivery
constexpr uint32_t STOP_RETRY_MS = 15UL * 60000UL; // one offer in this time while delivery is held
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
    uint32_t clockRevision = 0; // of the station clock when the record was chosen
    uint8_t bytes[lora_app::MAX_BYTES] = {};
};

inline bool reached(uint32_t now, uint32_t deadline) { return int32_t(now - deadline) >= 0; }

class Sender {
 public:
    Pending pending{};
    uint32_t nextId = 1;
    uint8_t notAdmittedStreak = 0, stop = STOP_NONE, lastResult = 0;
    uint32_t offered = 0, accepted = 0, retried = 0, droppedTelemetry = 0;

    // `stop` stays visible until an offer is admitted. Until the next offer is
    // due, held() is true; a change of path or meter does not shorten the hold.
    bool held() const { return holding; }
    // Call in every cycle. A wait that has passed stays passed, also when the
    // Gateway is away for longer than half the range of millis().
    void tick(uint32_t now) {
        if (holding && reached(now, holdUntil)) holding = false;
        if (pending.retryArmed && reached(now, pending.retryAt)) pending.retryArmed = false;
    }
    bool idle() const { return !pending.active; }

    // An outstanding snapshot must never block an archive during a long
    // beacon outage. The radio task finishes any already committed turn.
    bool canSelect() const { return idle() || pending.kind == KIND_TELEMETRY; }
    bool begin(uint8_t kind, uint8_t stream, uint32_t day, uint8_t index,
               const uint8_t *bytes, size_t length, uint32_t clockRevision = 0) {
        if (!canSelect() || !bytes || !length || length > lora_app::MAX_BYTES) return false;
        // A stored record can wait for the end of the hold, a snapshot would grow old.
        if (holding && kind == KIND_TELEMETRY) return false;
        if (pending.active) ++droppedTelemetry;
        Pending p;
        p.active = true; p.kind = kind; p.stream = stream; p.day = day; p.index = index;
        p.length = uint8_t(length);
        p.clockRevision = clockRevision;
        memcpy(p.bytes, bytes, length);
        p.id = takeId();
        pending = p;
        return true;
    }

    bool readyToOffer(uint32_t now) const {
        return pending.active && !pending.waiting && !pending.saving && !holding &&
               (!pending.retryArmed || reached(now, pending.retryAt));
    }
    // Call after the offer was handed to core 0.
    void offeredNow() { pending.waiting = true; pending.retryArmed = false; ++offered; }

    SenderEvent onResult(uint32_t id, uint8_t outcome, uint32_t now) {
        if (!pending.active || !pending.waiting || id != pending.id) return EVENT_NONE; // stale
        pending.waiting = false;
        lastResult = outcome;
        if (outcome != RESULT_NOT_ADMITTED) notAdmittedStreak = 0;
        // The radio reports these three only after the Gateway granted a turn.
        if (outcome == RESULT_ACCEPTED || outcome == RESULT_MISSING || outcome == RESULT_UNKNOWN) stop = STOP_NONE;
        if (outcome == RESULT_ACCEPTED) {
            ++accepted;
            if (pending.kind == KIND_DURABLE) { pending.saving = true; return EVENT_SAVE_CURSOR; }
            pending = Pending{};
            return EVENT_TELEMETRY_SENT;
        }
        if (outcome == RESULT_NOT_ADMITTED && notAdmittedStreak < NOT_ADMITTED_LIMIT) ++notAdmittedStreak;
        if (outcome == RESULT_TOO_LARGE && pending.kind == KIND_DURABLE) hold(STOP_TOO_LARGE, now);
        if (outcome == RESULT_NOT_ADMITTED && (stop || notAdmittedStreak >= NOT_ADMITTED_LIMIT)) hold(STOP_NOT_ADMITTED, now);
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
    // A durable record that was chosen under another clock can be from the future
    // now. An offer that the radio has, and an accepted record, are left alone.
    bool chosenUnderOtherClock(uint32_t clockRevision) const {
        return pending.active && pending.kind == KIND_DURABLE && !pending.waiting && !pending.saving &&
               pending.clockRevision != clockRevision;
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
    bool holding = false;
    uint32_t holdUntil = 0;
    void hold(StopReason reason, uint32_t now) { stop = reason; holding = true; holdUntil = now + STOP_RETRY_MS; }
    uint32_t takeId() { uint32_t id = nextId++; if (!nextId) nextId = 1; return id ? id : takeId(); }
};

// The Gateway tags a record with the last card fingerprint that it heard from
// this station. After a change of the card that is the old one, until a status
// of this start arrives. A Gateway that never accepts a status must not hold the
// records for ever: the wait ends after LIMIT statuses that had a turn on the air.
struct StationIdentity {
    static constexpr uint8_t LIMIT = 20; // one in 30 s, so about 10 minutes
    bool announced = false;
    uint8_t refused = 0;
    void result(uint8_t outcome) {
        if (outcome == RESULT_ACCEPTED) announced = true;
        else if ((outcome == RESULT_MISSING || outcome == RESULT_UNKNOWN) && refused < LIMIT) ++refused;
    }
    bool unconfirmed() const { return !announced && refused >= LIMIT; }
    bool open() const { return announced || unconfirmed(); }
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

// The radio and TLS compete for internal RAM. Run one path per boot.
constexpr uint64_t TRANSPORT_FAIL_MS = 10ULL * 60000;
constexpr uint64_t LORA_MAX_TURN_MS = 60ULL * 60000;
constexpr uint32_t TRANSPORT_MAGIC = 0x58505433; // XPT3

struct OfflineBackoff {
    uint8_t step;
    uint8_t wifiFailed;
};

constexpr uint8_t MAX_BACKOFF_STEP = 3;

inline uint64_t transportFailureWindow(OfflineBackoff backoff) {
    if (backoff.step >= MAX_BACKOFF_STEP) return LORA_MAX_TURN_MS;
    return TRANSPORT_FAIL_MS << backoff.step;
}

inline OfflineBackoff finishTransportTurn(OfflineBackoff backoff, Transport turn, bool succeeded) {
    if (succeeded) return {};
    if (turn == Transport::Https) backoff.wifiFailed = 1;
    if (turn == Transport::LoRa) {
        if (backoff.wifiFailed && backoff.step < MAX_BACKOFF_STEP) ++backoff.step;
        backoff.wifiFailed = 0;
    }
    return backoff;
}

inline Transport bootTransport(bool websiteHeader, bool stationConfigured,
                               bool softwareReset, uint32_t magic, uint32_t mode) {
    if (softwareReset && magic == TRANSPORT_MAGIC) {
        if (mode == uint32_t(Transport::Https) && websiteHeader && stationConfigured)
            return Transport::Https;
        if (mode == uint32_t(Transport::LoRa)) return Transport::LoRa;
    }
    return websiteHeader && stationConfigured ? Transport::Https : Transport::LoRa;
}

inline bool suspendHttps(bool websiteHeader, bool adaptiveRunning) {
    return websiteHeader && adaptiveRunning;
}

inline Transport retainedTransport(Transport preferred, bool wifiCapable) {
    return preferred == Transport::Https && !wifiCapable ? Transport::LoRa : preferred;
}

inline uint64_t transportAge(uint64_t now, uint64_t since) {
    return now >= since ? now - since : 0;
}

// Retained captures begin waiting for this path at boot. For new ones, use
// their capture time to account for discovery delay, then use uptime alone.
inline uint64_t durableWaitSince(uint64_t now, uint32_t utc, uint32_t captured) {
    const uint64_t age = utc >= captured ? uint64_t(utc - captured) * 1000 : 0;
    return age > now ? 0 : now - age;
}

inline bool loraTurnSuccess(uint64_t now, uint64_t lastBeacon, bool durablePending,
                            uint64_t durableSince) {
    return lastBeacon && transportAge(now, lastBeacon) < TRANSPORT_FAIL_MS &&
           (!durablePending || transportAge(now, durableSince) < TRANSPORT_FAIL_MS);
}

enum class TransportSwitch : uint8_t { Stay, WifiUnhealthy, BeaconMissing, DurableWaiting, WifiTrial };

inline TransportSwitch leaveLoRa(uint64_t now, uint64_t lastBeacon, bool durablePending,
                                 uint64_t durableSince, bool wifiCapable,
                                 uint64_t failureWindow = TRANSPORT_FAIL_MS) {
    if (!wifiCapable) return TransportSwitch::Stay;
    // No Gateway heard in this turn: the longer window of an outage would only
    // keep the station listening while the website may be back.
    if (!lastBeacon) failureWindow = TRANSPORT_FAIL_MS;
    if (transportAge(now, lastBeacon) >= failureWindow) return TransportSwitch::BeaconMissing;
    if (durablePending && transportAge(now, durableSince) >= failureWindow)
        return TransportSwitch::DurableWaiting;
    return now >= LORA_MAX_TURN_MS ? TransportSwitch::WifiTrial : TransportSwitch::Stay;
}

inline bool wifiHeartbeatSuccess(bool accepted, uint64_t now, bool durablePending,
                                 uint64_t durableSince) {
    return accepted && (!durablePending || transportAge(now, durableSince) <= TRANSPORT_FAIL_MS);
}

inline TransportSwitch leaveWifi(uint64_t now, uint64_t lastSuccess, bool loraConfigured,
                                 bool durablePending, uint64_t durableSince,
                                 uint64_t failureWindow = TRANSPORT_FAIL_MS) {
    if (!loraConfigured || now < failureWindow) return TransportSwitch::Stay;
    if (durablePending && transportAge(now, durableSince) >= failureWindow)
        return TransportSwitch::DurableWaiting;
    return transportAge(now, lastSuccess) >= failureWindow
        ? TransportSwitch::WifiUnhealthy : TransportSwitch::Stay;
}

inline bool restartDelayElapsed(uint32_t now, uint32_t requestedAt) {
    return reached(now, requestedAt + 800);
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
