// SPDX-License-Identifier: GPL-3.0-only
// False time against the real clock functions. The loop repeats the clock part of
// acquisition() once a second for some days, with the tracker of the power
// checkpoints and the gate of the gas hours. Every record is compared with the
// true time. `test_clock_trust table` prints today's rule beside the check.
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <utility>
#include <vector>
#include "checkpoint_log.h"
#include "clock_trust.h"
#include "ntp_carry.h"
#include "flow_hourly.h"
#include "pending_hours.h"

#define CHECK(x) do { if (!(x)) { std::fprintf(stderr, "FAIL line %d: %s\n", __LINE__, #x); std::exit(1); } } while (0)
using namespace fort;

namespace {
constexpr uint32_t OFFSET = 7 * 3600, SNTP_PERIOD = 3 * 3600;
constexpr uint32_t START = (BUILD_DATE_FLOOR_UTC / 86400 + 40) * 86400 + 1800; // 07:30 WIB
constexpr int64_t YEAR = 365 * 86400LL;

struct Case {
    const char *name;
    int64_t error;        // of the false answers, seconds
    uint32_t from, until; // the time of the false answers, seconds after START
    int64_t creep = 0;    // more error with each answer
    bool rtc = false;     // a good DS3231
    uint32_t rtcFail = 0; // it does not answer for two seconds at this time
    bool badRtc = false;  // it answers, but lost its time
    bool website = false; // a heartbeat every minute gives the skew
    int64_t websiteError = 0;
    uint32_t stall = 0;     // the difference is measured this much too late, every third time
    uint32_t late = 0;      // the answer of the time server is this old, every third time
    uint32_t reachable = 0; // the time server is reached only once in this many seconds
    int64_t rtcStart = 0;   // the DS3231 is wrong by this, but valid
    bool rtcDies = false;   // it never answers again after rtcFail
    uint32_t days = 3;
    int recorded = -1;      // newest recorded day against the start
};
struct Result {
    unsigned hoursRight = 0, hoursWrong = 0, pointsRight = 0, pointsWrong = 0, silent = 0;
    bool stopped = false, rtcWrong = false;
};

Result run(const Case &c, bool guarded) {
    Result r;
    NtpSync queue, used;
    ClockReference reference;
    NtpFilter filter;
    ClockSource source = ClockSource::NONE;
    uint32_t revision = 0, retained = uint32_t(int((START + OFFSET) / 86400) + c.recorded), lastUTC = 0, lastHour = 0;
    uint32_t skewRevision = UINT32_MAX, asked = 0, answers = 0, beats = 0;
    uint64_t skewMs = 0;
    bool known = false, repaired = false, rtcSet = c.rtc;
    int64_t rtcError = c.rtcStart, creep = 0, skew = 0;
    CaptureTracker log;
    flow_meter::HourGate gate;
    CaptureSource meter;
    meter.baud = 9600; meter.slave = 1; meter.parity = 'N';
    meter.ptNum = meter.ptDen = meter.ct = 1;
    const auto count = [&c](int64_t error, unsigned &right, unsigned &wrong) { ++(std::llabs(error) <= 5 + int64_t(c.late) ? right : wrong); };
    for (uint32_t s = 0; s < c.days * 86400; ++s) {
        const uint32_t truth = START + s;
        const uint64_t ms = 1000 + uint64_t(s) * 1000;
        const bool again = guarded && ntpAskAgainDue(filter.askAgain(), 0, queue.receivedMs, ms);
        if ((!answers ? s >= 5 : s >= asked + SNTP_PERIOD || again) && (!c.reachable || s % c.reachable == 5)) {
            const bool wrong = s >= c.from && s < c.until;
            asked = s;
            queue.receivedMs = ms;
            queue.utc = uint32_t(int64_t(truth) + (wrong ? c.error + creep : 0) - (++answers % 3 == 0 ? c.late : 0));
            if (wrong) creep += c.creep;
        }
        const bool rtcReadable = rtcSet && !(c.rtcFail && s >= c.rtcFail && (c.rtcDies || s < c.rtcFail + 2));
        const uint32_t rtcUTC = uint32_t(int64_t(truth) + rtcError);
        const WebsiteTime website(skewRevision == revision, skew, ms - skewMs);
        if (!guarded) used = queue;
        else if (queue.receivedMs && queue.receivedMs != filter.last())
            filter.take(queue, ms, reference, retained, OFFSET, website, used);
        uint32_t ntpUTC = 0;
        const bool ntpOK = used.read(ms, OFFSET, retained, ntpUTC);
        const bool rtcAccepted = rtcReadable && protectsRecordedDay(rtcUTC, OFFSET, retained);
        if (ntpOK && canRepairRtcFrom(used, ms, c.badRtc, rtcReadable, repaired, ntpUTC, OFFSET, retained) &&
            (!guarded || (source == ClockSource::NTP && (filter.confirmed() || website.confirmsStation())))) {
            repaired = rtcSet = true;
            rtcError = int64_t(ntpUTC) - truth;
        }
        const ClockSource next = selectClock(rtcAccepted, ntpOK);
        const uint32_t utc = next == ClockSource::RTC ? rtcUTC : ntpUTC;
        if (updateClockSource(source, next, revision)) {
            log.interrupt();
            if (!(known && next != ClockSource::NONE && clockContinues(lastUTC, utc, 1000))) gate.interrupt();
            known = false;
        }
        if (next == ClockSource::NONE) { ++r.silent; continue; }
        if (known && !clockContinues(lastUTC, utc, 1000)) { log.interrupt(); gate.interrupt(); ++revision; }
        known = true;
        lastUTC = reference.utc = utc;
        reference.atMs = ms;
        if (c.website && s % 60 == 30) {
            skew = int64_t(truth) + c.websiteError - utc - (++beats % 3 == 0 ? c.stall : 0);
            skewRevision = revision;
            skewMs = ms;
        }
        const uint32_t day = (utc + OFFSET) / 86400;
        if (day > log.day.number) { log.newDay(day); if (day > retained) retained = day; }
        log.tick(utc);
        if (log.day.number == day && log.due(utc) && log.sample(utc, utc, s + 1, meter))
            count(int64_t(utc) - truth, r.pointsRight, r.pointsWrong);
        const uint32_t hour = gate.begin(utc);
        uint32_t network = 0;
        if ((guarded && source == ClockSource::NTP && !filter.confirmed()) || !used.read(ms, OFFSET, 0, network)) network = 0;
        const bool ahead = hour && flow_meter::hourAhead(hour, utc, network, skewRevision == revision, int32_t(skew));
        if (hour && gate.finish(hour, utc, utc) && hour > lastHour && !ahead) {
            lastHour = hour;
            // The gas hours protect their day too, as retainedDay() does.
            if ((hour + OFFSET) / 86400 > retained) retained = (hour + OFFSET) / 86400;
            count(int64_t(utc) - truth, r.hoursRight, r.hoursWrong);
        }
    }
    r.stopped = source == ClockSource::NONE;
    r.rtcWrong = std::llabs(rtcError) > 5;
    return r;
}

void print(const char *name, const Result &r) {
    std::printf("%s %3u/%-2u %3u/%-2u %5.1f %-9s", name, r.hoursRight, r.hoursWrong, r.pointsRight, r.pointsWrong,
                r.silent / 3600.0, r.stopped ? "STOPPED" : r.rtcWrong ? "RTC WRONG" : "");
}
}

// Seconds with a wrong time in five days. No DS3231, no website: the station changes between
// Wi-Fi and LoRa with a controlled restart after each turn. Only its first time answer is false (+1 h).
static uint32_t wrongSecondsOverRestarts(unsigned wifi, unsigned lora, bool everyTurn) {
    const uint32_t end = 5 * 86400;
    ntp_carry::Record clockCarry{}, waitingCarry{};
    uint32_t t = 0, wrong = 0, answers = 0;
    bool wifiTurn = true, started = false;
    while (t < end) {
        const uint32_t boot = t, stop = boot + 60 * (wifiTurn ? wifi : lora);
        const auto ms = [&] { return 2000 + uint64_t(t - boot) * 1000; };
        NtpFilter filter;
        NtpSync queue, used, waiting;
        ClockReference reference;
        if (started) {
            ntp_carry::take(clockCarry, true, uint64_t(t) * 1000000, ms(), OFFSET, queue);
            if (ntp_carry::take(waitingCarry, true, uint64_t(t) * 1000000, ms(), OFFSET, waiting)) filter.resume(waiting);
        }
        uint32_t asked = 0;
        bool any = false;
        for (; t < stop && t < end; ++t) {
            const bool again = ntpAskAgainDue(filter.askAgain(), 2000, queue.receivedMs, ms());
            if ((wifiTurn || everyTurn) && (any ? t >= asked + 3600 || again : t == boot + 10)) {
                any = true; asked = t; queue = NtpSync{}; queue.receivedMs = ms();
                queue.utc = START + t + (answers++ ? 0 : 3600);
            }
            if (queue.receivedMs && queue.receivedMs != filter.last() && ms() >= queue.receivedMs)
                filter.take(queue, ms(), reference, START / 86400 - 1, OFFSET, WebsiteTime(), used);
            uint32_t utc = 0;
            if (!used.read(ms(), OFFSET, START / 86400 - 1, utc)) continue;
            reference = ClockReference(utc, ms());
            wrong += utc > START + t + 60;
        }
        ntp_carry::store(used, ms(), uint64_t(t) * 1000000, OFFSET, clockCarry);
        ntp_carry::store(filter.candidate(), ms(), uint64_t(t) * 1000000, OFFSET, waitingCarry);
        t += 5; started = true; wifiTurn = !wifiTurn;
    }
    return wrong;
}
int main(int argc, char **argv) {
    const uint32_t at = 86400, once = at + SNTP_PERIOD, day = 2 * 86400;
    std::vector<Case> cases = {
        {"no false answer", 0, 0, 0},
        {"NTP only, +10 years, one answer", 10 * YEAR, at, once},
        {"NTP only, +1 day, one answer", 86400, at, once},
        {"NTP only, +1 hour, one answer", 3600, at, once},
        {"NTP only, +5 minutes, one answer", 300, at, once},
        {"NTP only, -5 minutes, one answer", -300, at, once},
        {"NTP only, -1 hour, one answer", -3600, at, once},
        {"NTP only, -1 day, one answer", -86400, at, once},
        {"NTP only, 100 s more each answer, a day", 100, at, day, 100},
        {"the same, website reachable", 100, at, day, 100},
        {"DS3231 good, +10 years", 10 * YEAR, at, once},
        {"DS3231 silent for 2 s, +10 years", 10 * YEAR, at, once},
        {"DS3231 silent for 2 s, +1 hour", 3600, at, once},
        {"NTP only, +1 hour, two answers", 3600, at, at + 2 * SNTP_PERIOD},
        {"the same, website reachable", 3600, at, at + 2 * SNTP_PERIOD},
        {"first answer +1 day, no DS3231", 86400, 0, SNTP_PERIOD},
        {"first answer +60 years, no DS3231", 60 * YEAR, 0, SNTP_PERIOD},
        {"first answer +1 hour, DS3231 lost its time", 3600, 0, 60},
    };
    cases[9].website = true;
    cases[10].rtc = cases[11].rtc = cases[12].rtc = true;
    cases[11].rtcFail = cases[12].rtcFail = at + 600;
    cases[14].website = true;
    cases[17].badRtc = true;
    const int today = int((START + OFFSET) / 86400);
    const auto add = [&](const char *name, int64_t error = 0, uint32_t from = 0, uint32_t until = 0) -> Case & {
        cases.push_back({name, error, from, until});
        return cases.back();
    };
    // The station itself is wrong after a power cut, and right answers come once an hour.
    const size_t own = cases.size();
    add("first answer +3 days, then right each hour", 3 * 86400, 0, 60).reachable = 3600;
    add("first answer +1 hour, then right each hour", 3600, 0, 60).reachable = 3600;
    add("first answer -1 hour, then right each hour", -3600, 0, 60).reachable = 3600;
    add("first answer -3 days, then right each hour", -3 * 86400, 0, 60).reachable = 3600;
    // A DS3231 that is 130 s off, and then dies.
    const size_t drift = cases.size();
    for (uint32_t dies : {600u, 86400u, 86401u}) {
        Case &c = add(dies == 600 ? "DS3231 +130 s, dies after 10 min" : dies == at ? "the same, dies after a day" : "the same, website reachable");
        c.rtc = c.rtcDies = true; c.rtcStart = 130; c.rtcFail = dies; c.website = dies == 86401;
    }
    // From here on the station is right, or has no clock yet, and another part is wrong.
    const size_t right = cases.size();
    for (int64_t error : {90, -90, -7200, 7 * 3600, -86400, 86400}) {
        Case &c = add("NTP only, website +-90 s, -2 h, +7 h, -+1 day");
        c.website = true; c.websiteError = error; c.days = 8;
    }
    { Case &c = add("DS3231 good, website -2 hours"); c.rtc = c.website = true; c.websiteError = -7200; c.days = 8; }
    for (int64_t error : {3600, 86400}) {
        Case &c = add("website good, server +1 hour, +1 day for good", error, at, UINT32_MAX);
        c.website = true; c.days = 8;
    }
    { Case &c = add("new board, DS3231 of the year 2000"); c.badRtc = true; c.recorded = -today; }
    { Case &c = add("the same, website reachable"); c.badRtc = c.website = true; c.recorded = -today; }
    { Case &c = add("NTP only, every third answer 15 s old"); c.late = 15; c.days = 8; }
    { Case &c = add("website difference 100 s wrong after a stall"); c.website = true; c.stall = 100; c.days = 8; }
    add("switched off for 60 days, NTP only").recorded = -60;
    add("first answer +5 years, no DS3231", 5 * YEAR, 0, 60);
    { Case &c = add("NTP only, server reached once a day"); c.reachable = 86400; c.days = 8; }
    const bool table = argc > 1 && !std::strcmp(argv[1], "table");
    if (table) std::printf("right/wrong hours, right/wrong checkpoints, hours without a clock; possible are 24 hours a day\n");
    std::vector<Result> after;
    for (const auto &c : cases) {
        after.push_back(run(c, true));
        if (!table) continue;
        std::printf("%-46s %u d", c.name, unsigned(c.days));
        print("| today", run(c, false));
        print("| check", after.back());
        std::puts("");
    }
    if (table) return 0;
    // Once a clock ran, one false answer moves and loses nothing.
    CHECK(after[0].hoursRight == 72 && !after[0].hoursWrong && after[0].pointsRight > 20 && !after[0].pointsWrong);
    for (int i : {1, 2, 3, 4, 5, 6, 7, 8, 9, 10, 11, 12, 13, 14})
        CHECK(after[i].hoursRight == 72 && !after[i].hoursWrong && after[i].pointsRight == after[0].pointsRight &&
              !after[i].pointsWrong && !after[i].stopped);
    CHECK(!after[15].stopped);
    CHECK(after[17].hoursRight >= 70 && !after[17].rtcWrong);
    // A station that is wrong itself: one hour until the next answer, one until it is confirmed.
    for (size_t i = own; i < drift; ++i) CHECK(!after[i].stopped && after[i].hoursWrong <= 2);
    CHECK(after[own + 1].hoursRight >= 69 && after[own + 2].hoursRight >= 69 && after[own + 3].hoursRight >= 71);
    for (size_t i = drift; i < right; ++i) CHECK(!after[i].stopped && after[i].silent <= 3600);
    // Whoever else is wrong, a right station loses one hour at most.
    for (size_t i = right; i < cases.size(); ++i)
        CHECK(after[i].hoursRight + 1 >= cases[i].days * 24 && !after[i].hoursWrong && !after[i].pointsWrong &&
              !after[i].stopped && !after[i].rtcWrong && after[i].silent <= 3600);
    // The limits, one filter for each question.
    ClockReference reference(START, 5000);
    const auto taken = [&](int64_t error, const WebsiteTime &website, bool have = true) {
        NtpFilter filter;
        NtpSync answer, used;
        answer.receivedMs = 5000;
        answer.utc = uint32_t(START + error);
        if (have) { used.receivedMs = 5000; used.utc = START; }
        return filter.take(answer, 5000, reference, START / 86400, OFFSET, website, used);
    };
    const WebsiteTime none;
    CHECK(taken(120, none) && taken(-120, none) && !taken(121, none) && !taken(-121, none));
    CHECK(taken(60, WebsiteTime(true, 0)) && !taken(61, WebsiteTime(true, 0)));
    CHECK(taken(9000, WebsiteTime(true, 9000)) && !taken(0, WebsiteTime(true, 9000)));
    // A station without a network clock takes the answer that agrees with its DS3231.
    CHECK(taken(0, WebsiteTime(true, 9000), false));
    reference = ClockReference{};
    CHECK(taken(9000, none) && taken(30 * 86400, none) && !taken(32 * 86400, none) && !taken(60 * YEAR, none));
    CHECK(!taken(int64_t(BUILD_DATE_FLOOR_UTC) - 1 - START, none));
    // The clock that the website confirms keeps its second, however often a false answer comes.
    {
        NtpFilter filter;
        NtpSync used;
        used.receivedMs = 1500;
        used.utc = START;
        for (uint64_t ms = 2300; ms < 40ULL * 86400000; ms += 600700) {
            NtpSync wrong;
            wrong.receivedMs = ms;
            wrong.utc = START + uint32_t(ms / 1000) + 86400;
            const uint32_t utc = START + uint32_t((ms - 1500) / 1000);
            CHECK(!filter.take(wrong, ms, ClockReference(utc, ms), 0, OFFSET, WebsiteTime(true, 0), used));
            uint32_t now = 0;
            CHECK(used.read(ms, OFFSET, 0, now) && now == utc);
        }
    }
    // A time carried over a restart can start in the next second. It is asked again then.
    {
        NtpFilter filter;
        NtpSync carried, used;
        carried.receivedMs = 1000; carried.utc = START; carried.priorAgeMs = 60000;
        CHECK(!filter.take(carried, 700, ClockReference(), START / 86400, OFFSET, none, used) && !filter.last());
        CHECK(filter.take(carried, 1000, ClockReference(), START / 86400, OFFSET, none, used) && used.priorAgeMs == 60000);
    }
    // A station that changes its path restarts every few minutes. The right answer that waits
    // for its repetition is kept, so a false first answer ends as without restarts.
    for (const auto &turn : {std::make_pair(10u, 10u), std::make_pair(20u, 20u), std::make_pair(40u, 40u), std::make_pair(10u, 60u)})
        for (const bool everyTurn : {true, false}) {
            const uint32_t limit = everyTurn ? 3700 : 3 * 3600;
            const uint32_t wrong = wrongSecondsOverRestarts(turn.first, turn.second, everyTurn);
            if (wrong > limit) std::printf("turns %u/%u every=%d wrong=%u s\n", turn.first, turn.second, int(everyTurn), unsigned(wrong));
            CHECK(wrong && wrong <= limit);
        }
    CHECK(!ntpAskAgainDue(false, 0, 1, NTP_ASK_AGAIN_MS + 1) && ntpAskAgainDue(true, 0, 1, NTP_ASK_AGAIN_MS + 1));
    CHECK(!ntpAskAgainDue(true, 2, 1, 2 * NTP_ASK_AGAIN_MS));
    std::puts("PASS: one false time answer moves and loses no record while a clock is known, a right station loses one hour at most when the website or the time server is wrong, and a station that is wrong itself comes back");
}
