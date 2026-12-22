// SPDX-License-Identifier: GPL-3.0-only
#include "uplink_policy.h"
#include "adaptive_lora_sender.h"
#include "iot_contract.h"
#include <cassert>
#include <cstdio>
using namespace fort::iot;
namespace adaptive = fort::adaptive;

int main() {
    // Backoff steps, cap and Retry-After.
    assert(retryDelayMs(1, 0) == 5000 && retryDelayMs(2, 0) == 10000);
    assert(retryDelayMs(7, 0) == 300000 && retryDelayMs(200, 0) == 300000);
    assert(retryDelayMs(0, 0) == 5000);
    assert(retryDelayMs(1, 60) == 60000 && retryDelayMs(1, 5000) == 900000);

    { // C2: 20 deferred attempts, then one that is admitted and fails.
        RetryState stream;
        uint64_t now = 1000, local = 0;
        for (unsigned i = 0; i < 20; ++i) {
            assert(!retryDelayPending(now, local));
            local = now + LOCAL_DEFER_MS; // the only effect of Sent::Deferred
            now = local;
        }
        assert(now == 1000 + 20 * LOCAL_DEFER_MS);
        assert(stream.failures == 0 && stream.at == 0);
        stream.failed(now, 0, 0);
        assert(stream.at == now + 5000);
        stream.accepted();
        assert(stream.failures == 0 && stream.at == 0);
    }
    { // C5: every confirmed refusal has a next attempt and ends on acceptance.
        for (int http : {400, 409, 413, 415}) {
            assert(heartbeatSurvivesReadingRejection(http));
            Refusal r;
            assert(!r.waiting(0));
            r.refused(5000);
            assert(r.held && r.waiting(5000) && r.waiting(5000 + REFUSED_RETRY_MS - 1));
            assert(!r.waiting(5000 + REFUSED_RETRY_MS) && r.held);
            r.accepted();
            assert(!r.held && !r.waiting(5001));
        }
    }
    { // C3: 209 trend and 17 hourly records queued.
        unsigned trends = 209, hourly = 17, turns = 0, hourlyDone = 0;
        Durable last = Durable::None;
        while (trends || hourly) {
            const Durable next = nextDurable(trends > 0, hourly > 0, last);
            assert(next != Durable::None);
            ++turns;
            if (next == Durable::Hourly && !--hourly) hourlyDone = turns;
            if (next == Durable::Trend) --trends;
            last = next;
        }
        assert(turns == 226 && hourlyDone <= 34);
        // An hourly stream in backoff is not due, so trends use every turn.
        for (unsigned i = 0; i < 10; ++i) {
            last = nextDurable(true, false, last);
            assert(last == Durable::Trend);
        }
        assert(nextDurable(false, false, last) == Durable::None);
    }
    { // C20: 50 queued records, every answer is a refusal.
        unsigned retired = 0;
        RefusalStreak streak;
        for (unsigned i = 0; i < 50; ++i) retired += streak.mayRetire();
        assert(retired == 5);
        streak.accepted();
        assert(streak.mayRetire());
        // Single bad records between good ones never reach the limit.
        for (unsigned i = 0; i < 50; ++i) { streak.accepted(); assert(streak.mayRetire()); }
    }
    { // A slow live stream leaves turns for stored records.
        unsigned stored = 0;
        uint8_t row = 0;
        for (unsigned i = 0; i < 100; ++i) {
            if (liveMayGo(row, true)) ++row;
            else { ++stored; row = 0; }
        }
        assert(stored == 25);
        assert(liveMayGo(200, false));
    }
    { // A refused "Read now" sample is not repeated at the request spacing.
        const uint32_t request = 1793840400UL;
        assert(powerLiveDue(false, true, request, 0));
        assert(!powerLiveDue(false, true, request, request));
        assert(powerLiveDue(true, true, request, request)); // the normal interval still sends
        assert(powerLiveDue(true, false, 0, request));
        assert(!powerLiveDue(false, false, 0, 0));
        assert(powerLiveDue(false, true, request + 30, request)); // a newer request works
    }
    { // C12: one damaged day delays later days for a few scans, not for good.
        UnreadableDays days;
        bool first = false;
        for (unsigned i = 1; i < UnreadableDays::SCANS; ++i) assert(!days.skip(100, first) && !first);
        assert(days.skip(100, first) && first);
        assert(days.skip(100, first) && !first && days.count == 1);
        assert(!days.skip(105, first)); // a second damaged day is confirmed on its own
        assert(days.skip(100, first));
        for (unsigned i = 2; i < UnreadableDays::SCANS; ++i) assert(!days.skip(105, first));
        assert(days.skip(105, first) && first && days.count == 2);
    }
    { // C13: a three-day backlog, one record accepted per minute.
        const uint64_t minute = 60000, start = 5 * minute;
        const uint32_t boot = 1000000;
        uint64_t progress = 0;
        for (uint64_t now = start; now < 300 * minute; now += minute) {
            const uint32_t utc = boot + uint32_t(now / 1000);
            progress = now;
            const uint64_t waiting = adaptive::durableWaitSince(now, utc, boot - 3 * 86400);
            assert(waiting == 0); // older than this boot
            const uint64_t since = durableWaitStart(waiting, progress);
            assert(adaptive::leaveWifi(now, now, true, true, since) == adaptive::TransportSwitch::Stay);
        }
        // Without progress the wait still ends in a transport change.
        const uint64_t stalled = progress + adaptive::TRANSPORT_FAIL_MS;
        assert(adaptive::leaveWifi(stalled, stalled, true, true, durableWaitStart(0, progress)) ==
               adaptive::TransportSwitch::DurableWaiting);
    }
    puts("uplink policy: ok");
}
