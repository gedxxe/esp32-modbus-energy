// SPDX-License-Identifier: GPL-3.0-only
#include "uplink_policy.h"
#include "heap_admission.h"
#include "adaptive_lora_sender.h"
#include "iot_contract.h"
#include <cassert>
#include <cstdio>
using namespace fort::iot;
using fort::FileRead;
namespace adaptive = fort::adaptive;

int main() {
    // Backoff steps, cap and Retry-After.
    assert(retryDelayMs(1, 0) == 5000 && retryDelayMs(2, 0) == 10000);
    assert(retryDelayMs(7, 0) == 300000 && retryDelayMs(200, 0) == 300000);
    assert(retryDelayMs(0, 0) == 5000);
    assert(retryDelayMs(1, 60) == 60000 && retryDelayMs(1, 5000) == 900000);

    { // A heartbeat every 45 s while live values are accepted. Without them it is due
      // so early that its answer still finds the old lease of at least 25 s.
        assert(gasHeartbeatInterval(15, true, 114999, 100000) == 45);
        assert(gasHeartbeatInterval(15, true, 115000, 100000) == 15); // live values stopped
        assert(gasHeartbeatInterval(15, false, 100001, 100000) == 15); // nobody watches, or the last one failed
        assert(gasHeartbeatInterval(15, true, 5000, 0) == 15); // none accepted yet
        assert(gasHeartbeatInterval(60, true, 100001, 100000) == 60 && gasHeartbeatInterval(60, true, 200000, 100000) == 60);
        assert(LIVE_RENEWS_MS + 6000 < 25000);
    }
    { // Live gas values wait at most 15 s, unless the server names a time.
        RetryState live;
        for (unsigned i = 0; i < 20; ++i) live.failed(0, 0, 700, WATCHED_RETRY_MAX_MS);
        assert(live.at == 15700);
        live.failed(0, 60, 0, WATCHED_RETRY_MAX_MS);
        assert(live.at >= 60000);
    }
    { // A position that cannot be saved: at most 8 flash writes before the wait is 15 minutes.
        PositionRetry position;
        uint64_t now = 0;
        unsigned writes = 0;
        for (; now < 24 * 3600000ULL; now = position.at) { position.failed(now); ++writes; }
        assert(writes <= 8 + 24 * 4 && position.at - now <= 900000);
        position.saved();
        assert(!position.at && !position.failures);
    }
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
    { // C2b: memory runs out in 20 sessions, then one real failure.
        const NoReply lost = noReplyCause(false, false, true, false);
        assert(lost == NoReply::Memory && noReplyCause(false, false, false, true) == NoReply::Memory);
        assert(noReplyCause(true, false, true, true) == NoReply::Deferred);
        assert(noReplyCause(false, true, true, false) == NoReply::Network); // a refused certificate
        assert(noReplyCause(false, false, false, false) == NoReply::Network);
        RetryState stream;
        uint64_t now = 1000;
        for (unsigned i = 0; i < 20; ++i) {
            const uint32_t wait = localWaitMs(lost);
            if (!wait) stream.failed(now, 0, 0);
            assert(wait == 30000);
            now += wait;
        }
        assert(!stream.failures && localWaitMs(NoReply::Deferred) == LOCAL_DEFER_MS);
        assert(!localWaitMs(NoReply::Network));
        stream.failed(now, 0, 0);
        assert(stream.at == now + 5000);
    }
    { // C5: every confirmed refusal has a next attempt and ends on acceptance.
        Refusal r;
        assert(!r.waiting(0));
        r.refused(5000);
        assert(r.held && r.waiting(5000) && r.waiting(5000 + REFUSED_RETRY_MS - 1));
        assert(!r.waiting(5000 + REFUSED_RETRY_MS) && r.held);
        r.accepted();
        assert(!r.held && !r.waiting(5001));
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
    { // C21: 24 hours on rescue sessions, a 15 s heartbeat and a backlog.
        using namespace fort;
        const heap::Room low{45000, 20000};
        heap::Ledger ledger;
        heap::Rescue rescue;
        unsigned heartbeats = 0, stored = 0;
        uint64_t lastHeartbeat = 0, longest = 0, retryAt = 0;
        bool lastWasHeartbeat = false;
        for (uint64_t now = 1000; now < 24ULL * 3600000; now += 1000) {
            if (now < retryAt) continue;
            const bool small = rescue.due(now) && !heap::tlsFits(low, true);
            const bool heartbeatDue = !lastHeartbeat || now - lastHeartbeat >= 15000;
            const bool storedDue = heartbeats > 0; // readings need the clock check of a heartbeat
            const bool heartbeat = heartbeatTurn(rescue.active(now), heartbeatDue, storedDue, lastWasHeartbeat);
            if (ledger.beginTls(low, true, false, small) != heap::Admission::Go) {
                rescue.refused(now);
                retryAt = now + LOCAL_DEFER_MS;
                continue;
            }
            rescue.attempted(now);
            ledger.endTls();
            if (heartbeat) {
                if (lastHeartbeat && now - lastHeartbeat > longest) longest = now - lastHeartbeat;
                lastHeartbeat = now;
                ++heartbeats;
            } else {
                assert(heartbeats); // the first session belongs to the heartbeat
                ++stored;
            }
            lastWasHeartbeat = heartbeat;
        }
        printf("rescue day: %u heartbeats, %u stored records\n", heartbeats, stored);
        assert(heartbeats + stored > 1300);
        assert(stored * 100 >= (heartbeats + stored - 1) * 45);
        assert(longest < 180000); // the card stays Connected
        // Outside rescue mode, and without a stored record, nothing changes.
        assert(heartbeatTurn(false, true, true, true) && heartbeatTurn(true, true, false, true));
        assert(!heartbeatTurn(false, false, true, false));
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
    { // One rule for an archive day in the HTTPS and LoRa scans.
        static_assert(UnreadableDays::SCANS == 4, "the table below has one column per scan");
        struct Row { FileRead result; DayStep fresh[5], skipped; bool skips; } table[] = {
            {FileRead::Valid, {DayStep::Use, DayStep::Use, DayStep::Use, DayStep::Use, DayStep::Use}, DayStep::Use, false},
            {FileRead::Absent, {DayStep::Next, DayStep::Next, DayStep::Next, DayStep::Next, DayStep::Next}, DayStep::Next, false},
            {FileRead::Invalid, {DayStep::Wait, DayStep::Wait, DayStep::Wait, DayStep::Next, DayStep::Next}, DayStep::Next, true},
            {FileRead::Unreadable, {DayStep::Wait, DayStep::Wait, DayStep::Wait, DayStep::Wait, DayStep::Wait}, DayStep::Wait, false},
        };
        for (const Row &row : table) {
            UnreadableDays days;
            for (unsigned i = 0; i < 5; ++i) {
                bool skipped = true;
                assert(dayStep(row.result, 100, days, skipped) == row.fresh[i]);
                assert(skipped == (row.skips && i == 3)); // reported once
            }
            assert(days.count == (row.skips ? 1u : 0u));
            // The same results for a day that was skipped before.
            UnreadableDays before;
            before.skipped = 100;
            before.count = 1;
            bool skipped = true;
            assert(dayStep(row.result, 100, before, skipped) == row.skipped && !skipped && before.count == 1);
        }
        // Failed attempts never skip a day, and they do not count as scans of a damaged one.
        UnreadableDays days;
        bool skipped = false;
        for (unsigned i = 0; i < 100; ++i) assert(dayStep(FileRead::Unreadable, 100, days, skipped) == DayStep::Wait && !skipped);
        for (unsigned i = 0; i < 3; ++i) assert(dayStep(FileRead::Invalid, 100, days, skipped) == DayStep::Wait);
        assert(!days.count && dayStep(FileRead::Invalid, 100, days, skipped) == DayStep::Next && skipped);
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
