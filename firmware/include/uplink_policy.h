// SPDX-License-Identifier: GPL-3.0-only
#pragma once
#include "archive_file.h"
#include <algorithm>
#include <cstdint>

// Pure scheduling rules of the HTTPS uploader. Times are monotonic
// milliseconds. No rule here may end in a state without a next attempt.
namespace fort { namespace iot {

// An attempt that never reached the network waits this long. It says nothing
// about the server, so no failure count or backoff changes.
constexpr uint32_t LOCAL_DEFER_MS = 2000;
// Memory ran out while a session was open. The server is not at fault, so the
// wait is constant and no failure count changes.
constexpr uint32_t MEMORY_RETRY_MS = 30000;
// A confirmed refusal needs a correction on the server or in the binding.
// Ask again slowly, so that the correction works without a visit.
constexpr uint32_t REFUSED_RETRY_MS = 15UL * 60000UL;

// Refused: a disposable live sample that the server rejected for good.
enum class Sent : uint8_t { Accepted, Failed, Deferred, Refused };

inline uint32_t retryDelayMs(unsigned failures, uint32_t retrySeconds) {
    uint32_t delay = 5000UL << std::min(failures ? failures - 1 : 0U, 6U);
    delay = std::min<uint32_t>(delay, 300000UL);
    if (retrySeconds) delay = std::max<uint32_t>(delay, std::min<uint32_t>(retrySeconds, 900) * 1000UL);
    return delay;
}

// Who caused a request without an HTTP status.
enum class NoReply : uint8_t { Deferred, Memory, Network };
inline NoReply noReplyCause(bool deferred, bool certificateRefused, bool tlsMemory, bool clientMemory) {
    if (deferred) return NoReply::Deferred;
    return !certificateRefused && (tlsMemory || clientMemory) ? NoReply::Memory : NoReply::Network;
}
// Wait of all requests after a local cause; 0 for the network, whose stream backs off.
constexpr uint32_t localWaitMs(NoReply cause) {
    return cause == NoReply::Deferred ? LOCAL_DEFER_MS : cause == NoReply::Memory ? MEMORY_RETRY_MS : 0;
}

// Live gas values are sent only while the website asks for them, for 45 s at a
// time, so their wait may stay short: a lost request must not silence them for minutes.
constexpr uint32_t WATCHED_RETRY_MAX_MS = 15000;

// The answer to a live value renews the lease like a heartbeat, so a heartbeat only
// takes the place of a live value while they are accepted. The page renews 45 s
// every 20 s, so an answer leaves at least 25 s: a station whose live values stop
// goes back to the normal interval after 15 s, and at once when one fails.
// `renewed`: a lease is known and the last live value was accepted.
constexpr uint32_t WATCHED_HEARTBEAT_SECONDS = 45, LIVE_RENEWS_MS = 15000;
inline uint32_t gasHeartbeatInterval(uint32_t seconds, bool renewed, uint64_t now, uint64_t liveAcceptedAt) {
    return renewed && liveAcceptedAt && now - liveAcceptedAt < LIVE_RENEWS_MS ? std::max(seconds, WATCHED_HEARTBEAT_SECONDS) : seconds;
}

// Failure count and next attempt of one stream.
struct RetryState {
    uint8_t failures = 0;
    uint64_t at = 0;
    void accepted() { failures = 0; at = 0; }
    // `longest` limits the own backoff, never a time that the server asked for.
    void failed(uint64_t now, uint32_t retrySeconds, uint32_t jitter, uint32_t longest = 300000) {
        if (failures < 7) ++failures;
        const uint32_t delay = retryDelayMs(failures, retrySeconds);
        at = now + (retrySeconds ? delay : std::min(delay, longest)) + jitter;
    }
};

// The website has the record, but the station cannot save its new position. Each
// attempt writes to flash, so its wait grows by itself. Live values and trends that
// are accepted in between do not shorten it. 5 s, doubled up to 15 minutes.
struct PositionRetry {
    uint8_t failures = 0;
    uint64_t at = 0;
    void saved() { failures = 0; at = 0; }
    void failed(uint64_t now) {
        at = now + std::min<uint32_t>(5000UL << failures, 15UL * 60000UL);
        if (failures < 8) ++failures;
    }
};

// A stream held after a confirmed refusal. `held` stays visible while the slow
// retries continue and ends with the next accepted request of that stream.
struct Refusal {
    bool held = false;
    uint64_t at = 0;
    void refused(uint64_t now) { held = true; at = now + REFUSED_RETRY_MS; }
    void accepted() { held = false; at = 0; }
    bool waiting(uint64_t now) const { return held && now < at; }
};

// Hourly records are the source of consumption, so they get at least every
// second turn while a trend backlog drains.
enum class Durable : uint8_t { None, Trend, Hourly };
inline Durable nextDurable(bool trendDue, bool hourlyDue, Durable last) {
    if (trendDue && hourlyDue) return last == Durable::Hourly ? Durable::Trend : Durable::Hourly;
    return hourlyDue ? Durable::Hourly : trendDue ? Durable::Trend : Durable::None;
}

// A watched station sends live samples first. When each one takes longer than
// the live interval, stored records would never get a turn without this limit.
constexpr uint8_t LIVE_BURST_LIMIT = 3;
inline bool liveMayGo(uint8_t liveInARow, bool storedDue) {
    return !storedDue || liveInARow < LIVE_BURST_LIMIT;
}

// A heartbeat that is due goes first. In rescue mode only one session a minute
// starts, and a heartbeat is always due by then, so it takes at most every
// second session while a stored record waits.
inline bool heartbeatTurn(bool rescue, bool heartbeatDue, bool storedDue, bool lastWasHeartbeat) {
    return heartbeatDue && !(rescue && storedDue && lastWasHeartbeat);
}

// A "Read now" request sends a power sample at once. After a refusal the same
// request waits for the normal interval; a newer request is sent at once again.
inline bool powerLiveDue(bool periodic, bool requested, uint32_t request, uint32_t refused) {
    return periodic || (requested && request != refused);
}

// An archive day that cannot be read is skipped only after several scans in a
// row, because a delivery cursor that has passed it does not return.
struct UnreadableDays {
    static constexpr uint8_t SCANS = 4;
    uint32_t candidate = 0, skipped = 0, count = 0;
    uint8_t scans = 0;
    // True: go on to the next day. `first` is set once per skipped day.
    bool skip(uint32_t day, bool &first) {
        first = false;
        if (day <= skipped) return true;
        if (day != candidate) { candidate = day; scans = 0; }
        if (++scans < SCANS) return false;
        skipped = day;
        ++count;
        return first = true;
    }
};

// What a scan does with one archive day: send from it, go on to the next day, or
// stop and read the same day again later. Only Invalid can skip a day. `skipped`
// is set once per skipped day.
enum class DayStep : uint8_t { Use, Next, Wait };
inline DayStep dayStep(FileRead result, uint32_t day, UnreadableDays &days, bool &skipped) {
    skipped = false;
    switch (result) {
        case FileRead::Valid: return DayStep::Use;
        case FileRead::Absent: return DayStep::Next;
        case FileRead::Invalid: return days.skip(day, skipped) ? DayStep::Next : DayStep::Wait;
        case FileRead::Unreadable: break;
    }
    return DayStep::Wait;
}

// Next archive day of a scan that reads one day per call. 0: the scan ends here
// and starts again later at the oldest open day.
inline uint32_t nextScanDay(uint32_t day, uint32_t latest) { return day < latest ? day + 1 : 0; }

// A refusal retires one trend record. Many refusals in a row point at the
// server, so further records are kept until any trend record is accepted.
struct RefusalStreak {
    static constexpr uint8_t LIMIT = 5;
    uint8_t count = 0;
    bool mayRetire() {
        if (count >= LIMIT) return false;
        ++count;
        return true;
    }
    void accepted() { count = 0; }
};

// A clock that was ahead can leave a record from the future. It stays unsent until
// its time has come. No slot before it is recorded after the correction: gas hours
// go on after the newest stored one, and passed checkpoints are marked as missed.
inline bool fromFuture(uint32_t captured, uint32_t utc) { return utc && captured > utc; }

// A stored record waits for a path to the website from its discovery, or from
// its next attempt after an answer. Two states are not such a wait, because the
// other path ends at the same website: the website refused the record, or the
// station clock is ahead of the website and holds the record back.
inline bool heldForClock(bool skewKnown, bool clockSafe) { return skewKnown && !clockSafe; }
struct DurableWait {
    bool waiting;
    uint64_t since;
};
inline DurableWait durableAttempt(DurableWait wait, uint64_t now) { return wait.waiting ? wait : DurableWait{true, now}; }
// Start of the current wait for durable delivery. A backlog that still moves
// is not a failed path, so an answer about a record restarts the wait.
inline uint64_t durableWaitStart(uint64_t recordWaiting, uint64_t lastProgress) {
    return std::max(recordWaiting, lastProgress);
}

}} // namespace fort::iot
