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
            const int64_t delta = clock - int64_t(previous);
            if (delta < 0 || std::llabs(delta - 1) > 2) { gate.interrupt(); log.interrupt(); }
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
} // namespace

int main() {
    ageLimits();
    const struct { int step, hours, checkpoints; } cases[] = {
        {-15, 0, 0}, {-10, 0, 0}, {-3, 0, 0}, {-2, 0, 0}, {-1, 0, 0}, {1, 0, 0},
        {2, 0, 0}, {3, 4, 0}, {5, 6, 0}, {6, 7, 1}, {10, 11, 5}, {15, 16, 10}};
    for (const auto &item : cases) {
        Missing missing;
        for (uint32_t stepAt = HOUR - 600; stepAt < HOUR + 600; ++stepAt) clockStep(item.step, stepAt, missing);
        if (missing.hours != item.hours || missing.checkpoints != item.checkpoints) {
            std::fprintf(stderr, "FAIL step %d: %d hours, %d checkpoints missing\n", item.step, missing.hours, missing.checkpoints);
            return 1;
        }
    }
    std::puts("PASS: NTP clock holds 72 h, DS3231 repair only from an answer under 6 h, clock step records no hour or checkpoint twice and can miss only the one it jumps over");
    return 0;
}
