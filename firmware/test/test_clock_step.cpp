// SPDX-License-Identifier: GPL-3.0-only
// Age limits of the NTP clock, and what the first NTP answer after a long
// outage does to the hourly gas record and the five-minute trend slot when it
// moves the clock. The loop repeats the acquisition task once per second with
// the real gates and the continuity rule of main.cpp: a clock that differs
// from the elapsed time by more than two seconds interrupts the hour gate.
#include <cstdio>
#include <cstdlib>
#include <map>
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

// The clock jumps by `step` seconds when it would reach `stepAt`.
int clockStep(int step, uint32_t stepAt) {
    const uint32_t from = HOUR - 900, to = NEXT_HOUR + 120;
    flow_meter::HourGate gate;
    std::map<uint32_t, int> hours, slots;
    uint32_t previous = 0, lastSlot = 0, lastHour = 0;
    bool stepped = false;
    for (int64_t clock = from; clock < int64_t(to); ++clock) {
        if (!stepped && clock == int64_t(stepAt)) {
            clock += step;
            stepped = true;
        }
        const uint32_t utc = uint32_t(clock);
        if (previous) {
            const int64_t delta = clock - int64_t(previous);
            if (delta < 0 || std::llabs(delta - 1) > 2) gate.interrupt();
        }
        previous = utc;
        const uint32_t hour = gate.begin(utc);
        if (hour > lastHour) { lastHour = hour; ++hours[hour]; }
        if (iot::trendDue(utc, lastSlot, utc, 0)) { lastSlot = iot::trendSlot(utc); ++slots[lastSlot]; }
    }
    for (const auto &entry : hours) CHECK(entry.second == 1);
    for (const auto &entry : slots) CHECK(entry.second == 1);
    for (uint32_t slot = from + 300; slot < to; slot += 300) CHECK(slots.count(slot));
    CHECK(hours.count(NEXT_HOUR)); // the following hour is always recorded
    if (hours.count(HOUR)) return 0;
    // A known limit: only an hour that the clock jumped over can be missing.
    CHECK(step > 2 && stepAt <= HOUR && HOUR <= stepAt + uint32_t(step));
    return 1;
}
} // namespace

int main() {
    ageLimits();
    const struct { int step, missing; } cases[] = {
        {-15, 0}, {-10, 0}, {-3, 0}, {-2, 0}, {-1, 0}, {1, 0}, {2, 0}, {3, 4}, {10, 11}, {15, 16}};
    for (const auto &item : cases) {
        int missing = 0;
        for (uint32_t stepAt = HOUR - 600; stepAt < HOUR + 600; ++stepAt) missing += clockStep(item.step, stepAt);
        CHECK(missing == item.missing);
    }
    std::puts("PASS: NTP clock holds 72 h, DS3231 repair only from an answer under 6 h, clock step records no hour or slot twice and can miss only the hour it jumps over");
    return 0;
}
