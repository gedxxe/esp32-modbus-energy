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
    assert(!hourAhead(base, base + 1, 0) && !hourAhead(base, 0, 0));
    assert(hourAhead(base, base - 6, 0) && !hourAhead(base, base - 5, 0));
    assert(!hourAhead(base, base + 1, base - 1800)); // RTC drift
    assert(hourAhead(base, base + 1, base - 86400)); // wrong date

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
    puts("pending hours: ok");
}
