// SPDX-License-Identifier: GPL-3.0-only
#pragma once
#include <algorithm>
#include <cstdint>

// Pure scheduling rules of the HTTPS uploader. Times are monotonic
// milliseconds. No rule here may end in a state without a next attempt.
namespace fort { namespace iot {

// An attempt that never reached the network waits this long. It says nothing
// about the server, so no failure count or backoff changes.
constexpr uint32_t LOCAL_DEFER_MS = 2000;
// A confirmed refusal needs a correction on the server or in the binding.
// Ask again slowly, so that the correction works without a visit.
constexpr uint32_t REFUSED_RETRY_MS = 15UL * 60000UL;

enum class Sent : uint8_t { Accepted, Failed, Deferred };

inline uint32_t retryDelayMs(unsigned failures, uint32_t retrySeconds) {
    uint32_t delay = 5000UL << std::min(failures ? failures - 1 : 0U, 6U);
    delay = std::min<uint32_t>(delay, 300000UL);
    if (retrySeconds) delay = std::max<uint32_t>(delay, std::min<uint32_t>(retrySeconds, 900) * 1000UL);
    return delay;
}

// Failure count and next attempt of one stream.
struct RetryState {
    uint8_t failures = 0;
    uint64_t at = 0;
    void accepted() { failures = 0; at = 0; }
    void failed(uint64_t now, uint32_t retrySeconds, uint32_t jitter) {
        if (failures < 7) ++failures;
        at = now + retryDelayMs(failures, retrySeconds) + jitter;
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

// Start of the current wait for durable delivery. A backlog that still moves
// is not a failed path, so an accepted record restarts the wait.
inline uint64_t durableWaitStart(uint64_t recordWaiting, uint64_t lastProgress) {
    return std::max(recordWaiting, lastProgress);
}

}} // namespace fort::iot
