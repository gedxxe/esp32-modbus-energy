// SPDX-License-Identifier: GPL-3.0-only
#include "pending_hours.h"
#include <cassert>
#include <cstdio>
using namespace fort::flow_meter;

int main() {
    const uint32_t base = 1798700400; // a whole UTC hour
    assert(base % HOUR_SECONDS == 0);
    HourlyRecord record;
    { // A failing flash keeps later hours and stores all of them afterwards.
        PendingHours q;
        for (uint32_t i = 0; i < 3; ++i) {
            record.started = record.captured = base + i * HOUR_SECONDS;
            record.sample.total = i;
            assert(q.push(base + i * HOUR_SECONDS, record));
            for (unsigned k = 0; k < 1000; ++k) assert(q.result(HourlySave::Failed));
        }
        assert(!q.push(base + 2 * HOUR_SECONDS, record)); // the same hour once
        assert(q.size() == 3 && !q.lost());
        for (uint32_t i = 0; i < 3; ++i) {
            assert(q.hour() == base + i * HOUR_SECONDS && q.record().sample.total == i);
            assert(q.result(HourlySave::Saved));
        }
        assert(q.empty() && !q.lost() && !q.hour());
    }
    { // A full queue reports each lost hour.
        PendingHours q;
        for (uint32_t i = 0; i < PendingHours::CAPACITY + 2u; ++i) assert(q.push(base + i * HOUR_SECONDS, record));
        assert(q.size() == PendingHours::CAPACITY && q.lost() == 2 && q.hour() == base + 2 * HOUR_SECONDS);
        q.skipArchived(base + 3 * HOUR_SECONDS);
        assert(q.hour() == base + 4 * HOUR_SECONDS && q.lost() == 2);
    }
    { // Refused at once; an unreadable day only after repeated reads.
        PendingHours q;
        q.push(base, record);
        q.push(base + HOUR_SECONDS, record);
        assert(!q.result(HourlySave::Refused) && q.lost() == 1 && q.size() == 1);
        for (unsigned i = 1; i < PendingHours::UNREADABLE_LIMIT; ++i) assert(q.result(HourlySave::Unreadable));
        assert(!q.result(HourlySave::Unreadable) && q.empty() && q.lost() == 2);
        assert(q.result(HourlySave::Failed)); // nothing queued
    }
    // Future hours.
    const uint32_t now = base + 1, dayBehind = base - 86400;
    assert(!hourAhead(base, now, 0, false, 0) && !hourAhead(base, 0, 0, false, 0));
    assert(hourAhead(base, base - 6, 0, false, 0) && !hourAhead(base, base - 5, 0, false, 0));
    assert(!hourAhead(base, now, dayBehind, false, 0));      // C26: a wrong time server alone
    assert(!hourAhead(base, now, dayBehind, true, 0));       // the website agrees with the RTC
    assert(hourAhead(base, now, dayBehind, true, -86400));   // the website confirms the wrong date
    assert(hourAhead(base, now, 0, true, -86400));           // no network time, for example an intranet
    assert(hourAhead(base, now, 0, true, -40 * 86400));      // a month ahead
    assert(!hourAhead(base, now, now, true, -86400));        // network time supports the RTC
    assert(!hourAhead(base, now, 0, true, -1800) && !hourAhead(base, now, 0, true, 86400)); // drift, clock behind
    { // A refused hour is counted, a stored one is not.
        PendingHours q;
        q.push(base, record);
        assert(!q.result(hourAhead(base, now, dayBehind, true, -86400) ? HourlySave::Refused : HourlySave::Saved));
        assert(q.lost() == 1);
        q.push(base + HOUR_SECONDS, record);
        assert(q.result(hourAhead(base + HOUR_SECONDS, now + HOUR_SECONDS, dayBehind, false, 0)
                            ? HourlySave::Refused : HourlySave::Saved));
        assert(q.empty() && q.lost() == 1);
    }

    // A restart asked for at hh:59:58 waits until the hour is stored.
    assert(restartHeld(true, base - 2, false, 0));
    assert(restartHeld(true, base - 70, false, 0) && !restartHeld(true, base - 90, false, 0));
    assert(restartHeld(true, base + 10, false, 0));
    assert(!restartHeld(true, base + 60, false, 0));
    assert(restartHeld(true, base + 60, true, 0));
    assert(!restartHeld(true, base + 60, true, RESTART_HOLD_MS)); // flash keeps failing
    assert(!restartHeld(true, 0, false, 0));
    // Power checkpoint at 06:00 WIB = 23:00 UTC.
    const uint32_t six = base / 86400 * 86400 + 23 * HOUR_SECONDS;
    assert(restartHeld(false, six - 30, false, 0) && !restartHeld(false, six - 600, false, 0));
    assert(!restartHeld(false, six - 600, true, 0)); // hourly records belong to gas mode

    { // The restart button: the operator tries again until the hour is stored.
        const uint32_t quiet = base + 1800;
        RestartRequest button;
        assert(button.held(true, quiet, true, 5000) && button.held(true, quiet + 60, true, 65000));
        assert(!button.held(true, quiet + 120, false, 125000)); // stored
        // Flash keeps failing: ten minutes after the first request the restart is allowed.
        for (uint32_t at = 0; at < RESTART_HOLD_MS; at += 60000) assert(button.held(true, quiet, true, 200000 + at));
        assert(!button.held(true, quiet, true, 200000 + RESTART_HOLD_MS));
        // Not at the full hour, however long the wait was.
        assert(button.held(true, base + HOUR_SECONDS - 70, true, 200000 + RESTART_HOLD_MS + 60000));
        // A request from long ago does not count, and neither does one for an hour stored since.
        RestartRequest old;
        assert(old.held(true, quiet, true, 1000) && old.held(true, quiet, true, 1001 + RestartRequest::FORGET_MS));
        RestartRequest other;
        assert(other.held(true, quiet, true, 1000) && !other.held(true, quiet, false, 60000));
        assert(other.held(true, quiet, true, 1000 + RESTART_HOLD_MS));
        // Power: the checkpoint window only. Without a clock nothing is captured.
        RestartRequest power;
        assert(power.held(false, six - 30, false, 1000) && !power.held(false, six - 600, true, 2000));
        assert(!power.held(true, 0, false, 3000));
    }
    puts("pending hours: ok");
}
