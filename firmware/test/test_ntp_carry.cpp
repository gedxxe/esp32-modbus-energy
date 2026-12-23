// SPDX-License-Identifier: GPL-3.0-only
// NTP clock carried over a controlled restart.
#include <cstdio>
#include <cstdlib>
#include "ntp_carry.h"

#define CHECK(x) do { if (!(x)) { std::fprintf(stderr, "FAIL line %d: %s\n", __LINE__, #x); std::exit(1); } } while (0)

using namespace fort;
using namespace fort::ntp_carry;

namespace {
constexpr uint32_t OFFSET = 7 * 3600;
constexpr uint32_t BASE_UTC = 1797000000UL; // 2026-12 range
constexpr uint64_t HOUR_MS = 3600000ULL, MINUTE_MS = 60000ULL;

NtpSync answer(uint64_t receivedMs, uint32_t utc) {
    NtpSync s;
    s.receivedMs = receivedMs;
    s.utc = utc;
    return s;
}

// One controlled restart: store at `nowMs` of the old run, the restart takes
// `gapUs` on the RTC timer, take at `bootMs` of the new run.
bool restart(const NtpSync &before, uint64_t nowMs, uint64_t rtcUs, uint64_t gapUs,
             uint64_t bootMs, NtpSync &after, bool software = true) {
    Record r;
    if (!store(before, nowMs, rtcUs, OFFSET, r)) return false;
    return take(r, software, rtcUs + gapUs, bootMs, OFFSET, after);
}
} // namespace

int main() {
    // An answer one hour old survives a restart of 1.5 s, with its age and UTC.
    {
        const NtpSync before = answer(1000, BASE_UTC);
        const uint64_t now = 1000 + HOUR_MS + 250;
        NtpSync after;
        CHECK(restart(before, now, 7000000, 1500000, 900, after));
        uint32_t utc = 0;
        // UTC at the old run's `now` is BASE+3600.250 s; 1.5 s later it is BASE+3601.750 s.
        CHECK(after.read(900, OFFSET, 0, utc) && utc == BASE_UTC + 3601);
        CHECK(after.read(900 + 250, OFFSET, 0, utc) && utc == BASE_UTC + 3602);
        CHECK(after.read(900 + 249, OFFSET, 0, utc) && utc == BASE_UTC + 3601);
        const uint64_t age = after.ageMs(900);
        CHECK(age >= HOUR_MS + 1750 - 1 && age <= HOUR_MS + 1750 + 1);
    }
    // Started before the first whole second of the new run: the sample waits
    // for it and still gives the right UTC from then on.
    {
        const NtpSync before = answer(1000, BASE_UTC);
        NtpSync after;
        CHECK(restart(before, 1000 + 900, 0, 50000, 20, after)); // UTC BASE+0.950 s at boot
        uint32_t utc = 0;
        CHECK(after.receivedMs == 70 && after.utc == BASE_UTC + 1);
        CHECK(!after.read(69, OFFSET, 0, utc));
        CHECK(after.read(70, OFFSET, 0, utc) && utc == BASE_UTC + 1);
    }
    // Close to the NTP limit: two minutes of restart are too long, 30 s are not.
    {
        const uint64_t limit = NTP_MAX_AGE_MS;
        const NtpSync before = answer(1000, BASE_UTC);
        const uint64_t now = 1000 + limit - MINUTE_MS;
        NtpSync after;
        CHECK(!restart(before, now, 0, 2 * MINUTE_MS * 1000, 300, after));
        CHECK(restart(before, now, 0, 30 * 1000000ULL, 300, after));
        uint32_t utc = 0;
        CHECK(after.read(300, OFFSET, 0, utc));
        CHECK(!after.read(300 + 30 * 1000, OFFSET, 0, utc)); // the limit counts from the real answer
    }
    // Three restarts in a row add up the age.
    {
        NtpSync s = answer(1000, BASE_UTC);
        uint64_t rtc = 1000000;
        uint64_t total = 0;
        for (int i = 0; i < 3; ++i) {
            const uint64_t run = (i == 0 ? 1000 : 400) + 20 * MINUTE_MS;
            NtpSync next;
            CHECK(restart(s, run, rtc, 2000000, 400, next));
            total += 20 * MINUTE_MS + 2000;
            rtc += 2000000 + 20 * MINUTE_MS * 1000;
            CHECK(next.ageMs(400) + 1000 >= total && next.ageMs(400) <= total + 1000);
            s = next;
        }
        uint32_t utc = 0;
        CHECK(s.read(400, OFFSET, 0, utc) && utc >= BASE_UTC + 3605 && utc <= BASE_UTC + 3607);
    }
    // Refusals: wrong checksum, wrong reset reason, second use, too long, negative gap.
    {
        const NtpSync before = answer(1000, BASE_UTC);
        Record r;
        NtpSync after;
        CHECK(store(before, 5000, 1000000, OFFSET, r));
        Record damaged = r;
        damaged.bytes[5] ^= 1;
        CHECK(!take(damaged, true, 2000000, 300, OFFSET, after));
        Record copy = r;
        CHECK(!take(copy, false, 2000000, 300, OFFSET, after)); // power-on, watchdog, panic
        CHECK(!take(copy, true, 2000000, 300, OFFSET, after));  // cleared by the first boot
        copy = r;
        CHECK(take(copy, true, 2000000, 300, OFFSET, after));
        CHECK(!take(copy, true, 2000000, 300, OFFSET, after)); // used once
        copy = r;
        CHECK(!take(copy, true, 1000000 + MAX_GAP_US, 300, OFFSET, after));
        copy = r;
        CHECK(take(copy, true, 1000000 + MAX_GAP_US - 1, 300, OFFSET, after));
        copy = r;
        CHECK(!take(copy, true, 999999, 300, OFFSET, after));
        Record zero{};
        CHECK(!take(zero, true, 2000000, 300, OFFSET, after));
    }
    // No NTP answer (a clock from the DS3231 only) stores nothing.
    {
        Record r;
        for (auto &b : r.bytes) b = 0x5A;
        CHECK(!store(NtpSync{}, 5000, 1000000, OFFSET, r));
        NtpSync after;
        CHECK(!take(r, true, 2000000, 300, OFFSET, after));
        // An expired answer stores nothing either.
        CHECK(!store(answer(1000, BASE_UTC), 1000 + NTP_MAX_AGE_MS, 1000000, OFFSET, r));
    }
    // A carried answer is not an answer of this run.
    {
        NtpSync after;
        CHECK(restart(answer(1000, BASE_UTC), 2000, 0, 1000000, 300, after) && after.priorAgeMs > 0);
        CHECK(answer(1000, BASE_UTC).priorAgeMs == 0);
        // It never repairs the DS3231; an answer of this run still can.
        const uint32_t day = (BASE_UTC + OFFSET) / 86400;
        CHECK(!canRepairRtcFrom(after, 300, true, false, false, BASE_UTC, OFFSET, day));
        CHECK(canRepairRtcFrom(answer(1000, BASE_UTC), 1000, true, false, false, BASE_UTC, OFFSET, day));
    }
    std::puts("PASS: NTP clock carried over a controlled restart: age adds up, at most 5 min of restart, used once, only after a software reset, checksum and NTP limit enforced");
    return 0;
}
