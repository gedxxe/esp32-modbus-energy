// SPDX-License-Identifier: GPL-3.0-only
// Age limits of the NTP clock, and what the first NTP answer after a long
// outage does to the hourly gas record, the five-minute trend slot and the
// power checkpoint when it moves the clock. The loop repeats the acquisition
// task once per second with the real gates and the continuity rule of main.cpp:
// a clock that differs from the elapsed time by more than two seconds
// interrupts the hour gate.
#include <cstdio>
#include <cstdlib>
#include <map>
#include "checkpoint_log.h"
#include "clock_source.h"
#include "flow_hourly.h"
#include "iot_gas_contract.h"

#define CHECK(x) do { if (!(x)) { std::fprintf(stderr, "FAIL line %d: %s\n", __LINE__, #x); std::exit(1); } } while (0)

using namespace fort;

namespace {
constexpr uint32_t OFFSET = 7 * 3600;
constexpr uint32_t DAY = 1797984000UL - 1797984000UL % 86400;
constexpr uint32_t HOUR = DAY + 2 * 3600, NEXT_HOUR = HOUR + 3600;
constexpr uint64_t HOUR_MS = 3600000ULL;

void ageLimits() {
    NtpSync sync;
    sync.receivedMs = 1000;
    sync.utc = HOUR;
    const uint32_t day = (HOUR + OFFSET) / 86400;
    uint32_t utc = 0;
    // The clock holds for 72 hours without a new answer.
    CHECK(sync.read(1000 + 72 * HOUR_MS - 1, OFFSET, day, utc) && utc == HOUR + 72 * 3600 - 1);
    CHECK(!sync.read(1000 + 72 * HOUR_MS, OFFSET, day, utc));
    // The DS3231 is written only from an answer younger than six hours.
    CHECK(canRepairRtcFrom(sync, 1000 + 6 * HOUR_MS - 1, true, false, false, HOUR, OFFSET, day));
    CHECK(!canRepairRtcFrom(sync, 1000 + 6 * HOUR_MS, true, false, false, HOUR, OFFSET, day));
    CHECK(!canRepairRtcFrom(sync, 1000 + 7 * HOUR_MS, true, false, false, HOUR, OFFSET, day));
    // Never from an answer carried over a restart, however young.
    sync.priorAgeMs = 1;
    CHECK(!canRepairRtcFrom(sync, 1000, true, false, false, HOUR, OFFSET, day));
}

struct Missing { int hours = 0, checkpoints = 0; };

// The clock jumps by `step` seconds when it would reach `stepAt`.
void clockStep(int step, uint32_t stepAt, Missing &missing) {
    const uint32_t from = HOUR - 900, to = NEXT_HOUR + 120;
    flow_meter::HourGate gate;
    std::map<uint32_t, int> hours, slots;
    uint32_t previous = 0, lastSlot = 0, lastHour = 0;
    bool stepped = false;
    // 07:00 WIB is the third checkpoint, at 00:00 UTC.
    const uint32_t shift = DAY - HOUR;
    CaptureTracker log;
    log.newDay((DAY + OFFSET) / 86400);
    CHECK(captureTarget(log.day.number, 2) == DAY);
    CaptureSource source;
    source.baud = 9600; source.slave = 1; source.parity = 'N';
    source.ptNum = source.ptDen = source.ct = 1;
    uint32_t recordedAt = 0;
    for (int64_t clock = from; clock < int64_t(to); ++clock) {
        if (!stepped && clock == int64_t(stepAt)) {
            clock += step;
            stepped = true;
        }
        const uint32_t utc = uint32_t(clock);
        if (previous) {
            if (!clockContinues(previous, utc, 1000)) { gate.interrupt(); log.interrupt(); }
        }
        previous = utc;
        const uint32_t hour = gate.begin(utc);
        if (hour > lastHour) { lastHour = hour; ++hours[hour]; }
        // The uploader forgets a slot that lies after the clock.
        if (lastSlot > utc) lastSlot = 0;
        if (iot::trendDue(utc, lastSlot, utc, 0)) { lastSlot = iot::trendSlot(utc); ++slots[lastSlot]; }
        log.tick(utc + shift);
        if (log.due(utc + shift)) log.sample(utc + shift, utc + shift, 1000, source);
        const auto &point = log.day.points[2];
        if (point.status == CAPTURE_RECORDED) {
            if (!recordedAt) recordedAt = point.capturedUTC;
            CHECK(point.capturedUTC == recordedAt); // the first reading stays
        }
    }
    for (const auto &entry : hours) CHECK(entry.second == 1);
    // A backward step can offer the slot it returns over once more. The trend
    // ring then keeps the first point (test_gas_trend_store.cpp).
    for (const auto &entry : slots)
        CHECK(entry.second == 1 || (entry.second == 2 && step < 0 && entry.first < stepAt && stepAt - entry.first <= uint32_t(-step)));
    for (uint32_t slot = from + 300; slot < to; slot += 300) CHECK(slots.count(slot));
    CHECK(hours.count(NEXT_HOUR)); // the following hour is always recorded
    // A known limit: only a time that the clock jumped over can be missing.
    const bool jumped = step > 2 && stepAt <= HOUR && HOUR <= stepAt + uint32_t(step);
    if (!hours.count(HOUR)) { CHECK(jumped); ++missing.hours; }
    if (!recordedAt) {
        CHECK(jumped && log.day.points[2].status == CAPTURE_MISSED);
        ++missing.checkpoints;
    }
}

// The DS3231 gives no answer from `failAt` on, for `length` ms. The NTP clock is
// `ahead` seconds away from it. The loop repeats main.cpp four times a second
// with the real gate: choice of the source, start time, reading, end time.
// Returns the number of records of the hour.
int sourceChange(int ahead, uint32_t failAt, uint32_t length) {
    flow_meter::HourGate gate;
    ClockSource current = ClockSource::RTC;
    uint32_t revision = 1, lastUTC = 0, lastMs = 0, retryAt = 0;
    bool known = false;
    int records = 0;
    const uint32_t first = HOUR - 60;
    const auto rtc = [&](uint32_t ms, uint32_t &utc) {
        utc = first + ms / 1000;
        return ms < failAt || ms >= failAt + length;
    };
    const auto ntp = [&](uint32_t ms) { return uint32_t(int64_t(first + ms / 1000) + ahead); };
    for (uint32_t ms = 0; ms < 90000; ms += 250) {
        uint32_t utc = 0;
        const ClockSource source = selectClock(rtc(ms, utc), true);
        if (source == ClockSource::NTP) utc = ntp(ms);
        updateClockSource(current, source, revision);
        if (known && !clockContinues(lastUTC, utc, ms - lastMs)) gate.interrupt();
        known = true;
        lastUTC = utc;
        lastMs = ms;
        if (!gate.due(utc) || ms < retryAt) continue;
        const auto read = [&](uint32_t at, uint32_t &out) {
            if (current == ClockSource::RTC) return rtc(at, out);
            out = ntp(at);
            return true;
        };
        uint32_t started = 0, captured = 0;
        if (!read(ms + 20, started)) { retryAt = ms + 500; continue; }
        const uint32_t hour = gate.begin(started);
        if (!read(ms + 120, captured)) captured = 0;
        if (gate.finish(hour, started, captured)) {
            CHECK(hour == HOUR && started >= HOUR && captured >= started && captured <= HOUR + 5);
            ++records;
        } else if (hour && !captured) {
            retryAt = ms + 500;
        }
    }
    return records;
}
void sourceChanges() {
    unsigned jumps = 0;
    for (uint32_t failAt = 50000; failAt < 70000; failAt += 10) {
        for (uint32_t length : {5u, 300u, 2000u, 200000u}) {
            // The clocks agree: the hour is read once, whenever the DS3231 fails.
            CHECK(sourceChange(0, failAt, length) == 1);
            // The way back from a clock that is ahead is a step back, and that can lose the hour.
            if (length == 200000) CHECK(sourceChange(1, failAt, length) == 1);
            for (int ahead : {-15, -2, -1, 1, 2, 3, 6, 15}) CHECK(sourceChange(ahead, failAt, length) <= 1);
        }
        // The NTP clock jumps over the hour: it stays lost, also when the new
        // time lies inside the five seconds.
        const uint32_t before = HOUR - 60 + (failAt + 249) / 250 * 250 / 1000;
        for (int ahead : {4, 6, 15}) {
            if (before >= HOUR || before + uint32_t(ahead) < HOUR) continue;
            CHECK(sourceChange(ahead, failAt, 200000) == 0);
            ++jumps;
        }
    }
    CHECK(jumps > 1000);
}

// A DS3231 with a loose wire fails and answers again for ten minutes. NTP is
// `ahead` ms away from it, or there is none. Returns how often the uplink had
// to start again with its clock; the loop repeats main.cpp every 50 ms.
uint32_t looseWire(bool ntp, int ahead, uint32_t goodMs, uint32_t badMs) {
    ClockSource current = ClockSource::NONE;
    uint32_t revision = 0, lastUTC = 0, lastMs = 0;
    for (uint32_t ms = 0; ms < 600000; ms += 50) {
        const bool rtc = ms % (goodMs + badMs) < goodMs;
        const ClockSource source = selectClock(rtc, ntp);
        const uint32_t utc = source == ClockSource::NONE ? 0
            : HOUR + uint32_t(int64_t(ms) + 5000 + (source == ClockSource::NTP ? ahead : 0)) / 1000;
        updateClockSource(current, source, revision, sameTime(source, lastUTC, utc, ms - lastMs));
        if (source != ClockSource::NONE) { lastUTC = utc; lastMs = ms; }
    }
    return revision;
}
void looseWires() {
    for (uint32_t good : {50u, 700u, 1000u, 5000u, 20350u}) {
        for (uint32_t bad : {50u, 5000u, 10000u, 40150u}) {
            for (int ahead : {-1000, -999, -400, 0, 1, 400, 999, 1000}) CHECK(looseWire(true, ahead, good, bad) == 1);
            CHECK(looseWire(false, 0, good, bad) == 1);
            // Clocks that disagree: every change is a new time.
            for (int ahead : {-4000, 4000}) CHECK(looseWire(true, ahead, good, bad) > 10);
        }
    }
    // The limit, a first clock, and a clock that returns after a break.
    for (int error = -5; error <= 5; ++error)
        CHECK(sameTime(ClockSource::RTC, HOUR, uint32_t(int(HOUR) + 60 + error), 60000) == (error >= -2 && error <= 2));
    CHECK(!sameTime(ClockSource::RTC, 0, HOUR, 0) && !sameTime(ClockSource::NONE, 0, 0, 0));
    CHECK(sameTime(ClockSource::NONE, HOUR, 0, 50) && !sameTime(ClockSource::NTP, HOUR, HOUR + 90, 60000));
}
} // namespace

int main() {
    looseWires();
    ageLimits();
    sourceChanges();
    const struct { int step, hours, checkpoints; } cases[] = {
        {-15, 0, 0}, {-10, 0, 0}, {-3, 0, 0}, {-2, 0, 0}, {-1, 0, 0}, {0, 0, 0}, {1, 0, 0},
        {2, 0, 0}, {3, 4, 0}, {5, 6, 0}, {6, 7, 1}, {10, 11, 5}, {15, 16, 10}};
    for (const auto &item : cases) {
        Missing missing;
        for (uint32_t stepAt = HOUR - 600; stepAt < HOUR + 600; ++stepAt) clockStep(item.step, stepAt, missing);
        if (missing.hours != item.hours || missing.checkpoints != item.checkpoints) {
            std::fprintf(stderr, "FAIL step %d: %d hours, %d checkpoints missing\n", item.step, missing.hours, missing.checkpoints);
            return 1;
        }
    }
    std::puts("PASS: NTP clock holds 72 h, DS3231 repair only from an answer under 6 h, clock step records no hour or checkpoint twice and can miss only the one it jumps over, a change to a clock that agrees keeps the hour");
    return 0;
}
