// SPDX-License-Identifier: GPL-3.0-only
#pragma once
#include "flow_hourly.h"
#include "iot_archive_path.h"

namespace fort { namespace flow_meter {

// Refused: the archive can never take this hour. Unreadable: two valid copies of
// its day file disagree. Failed: a lock, memory or flash error, including a file
// that could not be opened. Try again.
enum class HourlySave : uint8_t { Saved, Refused, Unreadable, Failed };

// Hours that were read from the meter and are not in flash yet. A failing
// flash write no longer stops later captures. The oldest hour is stored first,
// because the archive refuses an hour once a later one of its day exists.
class PendingHours {
public:
    static constexpr uint8_t CAPACITY = 6, UNREADABLE_LIMIT = 30;

    bool empty() const { return !count_; }
    uint8_t size() const { return count_; }
    uint32_t hour() const { return count_ ? items_[0].hour : 0; }
    uint32_t latest() const { return count_ ? items_[count_ - 1].hour : 0; }
    const HourlyRecord &record() const { return items_[0].record; }
    uint32_t lost() const { return lost_; }

    bool push(uint32_t hour, const HourlyRecord &record) {
        if (!hour || hour <= latest()) return false;
        if (count_ == CAPACITY) { pop(); ++lost_; }
        items_[count_].hour = hour;
        items_[count_].record = record;
        items_[count_++].unreadable = 0;
        return true;
    }
    // Apply the result for the oldest hour. False: that hour was given up.
    bool result(HourlySave save) {
        if (!count_) return true;
        if (save == HourlySave::Saved) { pop(); return true; }
        if (save == HourlySave::Failed) return true;
        if (save == HourlySave::Unreadable && ++items_[0].unreadable < UNREADABLE_LIMIT) return true;
        pop();
        ++lost_;
        return false;
    }
    void skipArchived(uint32_t archived) { while (count_ && items_[0].hour <= archived) pop(); }

private:
    struct Item { uint32_t hour = 0; HourlyRecord record{}; uint8_t unreadable = 0; } items_[CAPACITY];
    uint8_t count_ = 0;
    uint32_t lost_ = 0;
    void pop() {
        for (uint8_t i = 1; i < count_; ++i) items_[i - 1] = items_[i];
        --count_;
    }
};

// An hour in the future would stop every capture until that time is reached.
// The active clock may be off by the capture window. A second source is needed
// to call the active clock itself wrong: the website must place the hour more
// than an hour ahead. Network time never refuses an hour, but it can support
// the active clock against the website. In doubt the hour is stored.
inline bool hourAhead(uint32_t hour, uint32_t activeUTC, uint32_t networkUTC, bool websiteKnown,
                      int32_t websiteSkew) {
    if (!activeUTC) return false;
    if (hour > activeUTC + CAPTURE_WINDOW_SECONDS) return true;
    if (!websiteKnown || int64_t(hour) <= int64_t(activeUTC) + websiteSkew + HOUR_SECONDS) return false;
    return !networkUTC || hour > networkUTC + HOUR_SECONDS;
}

// A controlled restart waits while the next capture is close or an hour exists
// only in RAM. The lead covers a boot before the boundary. `heldMs` bounds the
// wait for flash that keeps failing.
constexpr uint32_t RESTART_LEAD_SECONDS = 60, RESTART_HOLD_MS = 10UL * 60000UL;
inline bool restartHeld(bool gas, uint32_t utc, bool hourPending, uint64_t heldMs) {
    if (gas && hourPending && heldMs < RESTART_HOLD_MS) return true;
    if (!utc) return false;
    for (uint32_t ahead = 0; ahead <= RESTART_LEAD_SECONDS; ahead += CAPTURE_WINDOW_SECONDS)
        if (gas ? hourWindowProtected(utc + ahead) : iot::checkpointWindowProtected(utc + ahead)) return true;
    return false;
}

// The same rule for the restart button. The operator is told to try again, so
// the wait for a pending hour runs from the first refused request. It starts
// again when nothing was pending at a request, or after a long time without one.
class RestartRequest {
public:
    static constexpr uint32_t FORGET_MS = 2 * RESTART_HOLD_MS;

    bool held(bool gas, uint32_t utc, bool hourPending, uint64_t now) {
        if (!hourPending) waiting_ = false;
        else if (!waiting_ || now - last_ > FORGET_MS) { waiting_ = true; since_ = now; }
        last_ = now;
        return restartHeld(gas, utc, hourPending, waiting_ ? now - since_ : 0);
    }

private:
    bool waiting_ = false;
    uint64_t since_ = 0, last_ = 0;
};

}} // namespace fort::flow_meter
