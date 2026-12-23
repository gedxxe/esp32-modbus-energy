// SPDX-License-Identifier: GPL-3.0-only
// A long random fault run for the uploader: weeks of a gas station and of a power
// station against a website that checks every record.
//
// The real worker of iot_uplink.cpp, the hourly archive and the trend ring run on a
// simulated clock and on files in memory (soak_stub/LittleFS.h). A seed gives a list
// of faults. After it the website stays healthy, and the checks marked "Invariant"
// must hold. The result depends only on the list, so after a failure the test removes
// events as long as the same check still fails, and prints the ones that are left.
//
// main.cpp is not compiled here. Its captures, its gas queue, the choice for LoRa and the
// change of the path are modelled by hand, so a later change there is not noticed.
// Not covered at all:
//   the time after a start without a usable DS3231 (NTP, the carried clock)
//   failed reads of the meter and their repetition
//   NVS writes that fail or that a power cut ends
//   a file lock that is busy while the station starts
//   a LoRa position that stays after a new website registration
//   network time as support for the clock when an hour lies ahead
//   the radio link and the Gateway, which always delivers what it accepted
//
//   test_uplink_soak                    the fixed cases and seeds of the CI
//   test_uplink_soak fixed              only the fixed cases
//   test_uplink_soak FIRST COUNT [DAYS] more seeds, each for both kinds of station
//   SOAK_PLAYS=N                        tries to shorten a list, 400 without it
//   SOAK_TRACE=1                        also prints every request of a shortened run
#include <stdio.h>
#if !__has_include(<ArduinoJson.h>) || __has_include("../include/iot_credentials.local.h")
#include <LittleFS.h>
static_assert(sizeof(&LittleFS), "used");
uint64_t testMicros = 0; // for the archives, which are linked in any case
bool testLockBusy = false;
SoakFlash flash;
int main() { puts("SKIP: the uplink soak test needs ArduinoJson and no private credential header"); }
#else
#include <ArduinoJson.h>
#include <set>
#include <vector>
#include "../src/iot_uplink.cpp"
#include "archive_retention.h"
#include "pending_hours.h"
#include "refused_records.h"
#include "adaptive_lora_sender.h"

uint64_t testMicros = 0; // since the start of the station
bool testLockBusy = false;
SoakFlash flash;

using namespace fort;
using namespace fort::iot;

namespace {
constexpr uint32_t START = 1766455200; // 2025-12-23 02:00 UTC, 09:00 WIB
constexpr uint64_t SECOND = 1000, MINUTE = 60 * SECOND, HOUR = 60 * MINUTE, DAY = 24 * HOUR;
constexpr uint32_t LOCAL_OFFSET = CAPTURE_OFFSET;

uint32_t mix(uint32_t a, uint32_t b) {
    uint32_t h = a * 2654435761u ^ (b + 0x9e3779b9u + (a << 6) + (a >> 2));
    h ^= h >> 15; h *= 0x85ebca6bu; h ^= h >> 13; h *= 0xc2b2ae35u;
    return h ^ h >> 16;
}
uint32_t hashText(const std::string &s) {
    uint32_t h = 2166136261u;
    for (char c : s) h = (h ^ uint8_t(c)) * 16777619u;
    return h;
}
struct Random {
    uint32_t state, turn;
    uint32_t next() { return state = mix(state, ++turn); }
    uint32_t below(uint64_t n) { return uint32_t(next() % n); }
    template<class T, size_t N> const T &pick(const T (&list)[N]) { return list[below(N)]; }
};

// ------------------------------------------------------------------- events
enum Kind { SITE, REFUSE, WIFI, RESTART, CUT, WRITES, NO_FILE, FLASH_FAULT, MEMORY, LOCK, CLOCK, NO_CLOCK, CARD, WATCH, NO_GATEWAY };
const char *const KIND[] = {"website answers", "website refuses the next records", "Wi-Fi away", "restart", "power cut at a flash write",
                            "flash writes fail", "files cannot be opened (ENOMEM)", "flash fault when reading (EIO)", "no memory for a session",
                            "file lock busy", "station clock wrong", "no station clock", "new registration", "somebody watches", "no Gateway in reach"};
struct Mode { int http; const char *text; int retryAfter; const char *what; };
enum { SILENT = -1, STORED_THEN_CUT = -2, NO_MEMORY = -3, PORTAL = -4 };
const Mode MODE[] = {
    {400, "INVALID_IOT_EVENT", 0, "400"}, {409, "EVENT_CONFLICT", 0, "409"}, {413, "BODY_TOO_LARGE", 0, "413"},
    {401, "DEVICE_UNAUTHORIZED", 0, "401"}, {403, "DEVICE_BINDING_MISMATCH", 0, "403"},
    {429, "RATE_LIMITED", 0, "429"}, {429, "RATE_LIMITED", 60, "429, Retry-After 60"}, {429, "RATE_LIMITED", 900, "429, Retry-After 900"},
    {500, "", 0, "500"}, {503, "IOT_NOT_CONFIGURED", 0, "503"}, {503, "IOT_GAS_NOT_READY", 0, "503 gas not ready"},
    {503, "IOT_GAS_TREND_NOT_READY", 0, "503 trend not ready"}, {502, "", 0, "502"},
    {SILENT, "", 0, "no answer"}, {STORED_THEN_CUT, "", 0, "stored, then the connection is cut"},
    {NO_MEMORY, "", 0, "memory runs out in the session"}, {PORTAL, "", 0, "200 from a portal"},
};
constexpr unsigned MODES = sizeof(MODE) / sizeof(MODE[0]);
enum Stream { STORED, TREND, LIVE, BEAT, STREAMS };
const char *const STREAM[] = {"stored record", "trend", "live", "heartbeat"};
struct Place { const char *text, *what; };
const Place PLACE[] = {{"", "all files"}, {"/iot_", "position files"}, {"/gh", "hourly files"}, {"/gt", "trend files"}, {"/c", "checkpoint files"}};

struct Happening {
    uint64_t at = 0, length = 0;
    Kind kind = SITE;
    uint32_t mode = 0, target = 0; // meaning depends on the kind
    int32_t amount = 0;
    bool active(uint64_t now) const { return now >= at && now < at + length; }
};
std::string when(uint64_t t) {
    char out[60];
    snprintf(out, sizeof(out), "day %u %02u:%02u:%02u", unsigned(t / DAY), unsigned(t / HOUR % 24), unsigned(t / MINUTE % 60), unsigned(t / SECOND % 60));
    return out;
}
std::string describe(const Happening &e) {
    std::string out = when(e.at) + "  " + KIND[e.kind];
    if (e.kind == SITE) {
        out += std::string(" ") + MODE[e.mode].what + " to " + std::to_string(e.amount) + " % of";
        for (unsigned s = 0; s < STREAMS; ++s) if (e.target >> s & 1) out += std::string(" ") + STREAM[s];
    }
    if (e.kind == REFUSE) out += ": " + std::to_string(e.amount) + " records, " + MODE[e.mode].what + (e.target ? ", for good" : "");
    if (e.kind == CUT) out += ", step " + std::to_string(e.amount);
    if (e.kind == WRITES || e.kind == NO_FILE || e.kind == FLASH_FAULT) out += std::string(", ") + PLACE[e.target].what;
    if (e.kind == NO_FILE || e.kind == FLASH_FAULT) out += ", " + std::to_string(e.amount) + " % of the calls";
    if (e.kind == WRITES) out += e.mode == 0 ? ", no open" : e.mode == 1 ? ", short" : ", rename and remove";
    if (e.kind == CLOCK) out += " by " + std::to_string(e.amount) + " s";
    if (e.length) out += ", for " + std::to_string(e.length / SECOND) + " s";
    return out;
}

// ------------------------------------------------------- the run and its state
struct Broken { std::string check, detail; }; // a check failed
struct Restart {};                            // the station starts again
struct Finished {};

struct Record {
    std::string body;             // as the website must have it
    uint32_t captured = 0, day = 0;
    uint8_t index = 0;
    uint64_t since = 0;           // in the archive since
    unsigned stored = 0;          // registrations that have it
    bool skipped = false;         // passed while the flash did not return its day
    bool rejected = false;        // the ring gave it up
    bool givenUp = false;         // left the full list of refused records
    int refused = 0;              // status of the last refusal
    bool delivered() const { return stored > 0; }
};
struct Totals {
    uint64_t requests = 0, records = 0, trends = 0, duplicates = 0, starts = 0, refusedTrends = 0, conflicts = 0, skipped = 0;
    uint64_t setAside = 0, changes = 0, repeated = 0, expired = 0;
    uint64_t givenUp = 0;
    uint64_t held = 0, overLora = 0, fromFuture = 0, passedStaged = 0, fullTrendFile = 0;
    unsigned uploadWrites = 0, allWrites = 0, failedWrites = 0, quietWrites = 0;
    uint64_t future = 0, checkedCaptures = 0, lostInRam = 0;
    double days = 0;
} totals;

struct Run {
    bool gas = false, lora = false, loraOnly = false, gateway = false; // gateway: in reach now
    uint32_t seed = 0;
    std::vector<Happening> events;
    std::vector<bool> spent;               // events that happen once
    uint64_t end = 0, stop = UINT64_MAX, booted = 0;          // `booted`: start of the station on the clock of the run
    // the faults that are active now, renewed at every edge
    uint64_t nextEdge = 0, healthySince = 0, clockSince = 0;
    bool wifi = true, clockLost = false, noMemory = false, watched = false, faultless = true;
    int32_t ahead = 0;
    uint32_t calls = 0;                    // of the flash during a fault
    int cutIn = -1;                        // flash steps until the power cut
    // the website
    unsigned card = 0;
    std::map<std::string, std::string> website; // registration and event ID -> body
    std::map<std::string, size_t> refusing;     // event ID -> event that refuses it
    std::map<size_t, int> refusedBy;            // event -> number of records
    // the records of the station: STORED and TREND
    std::map<std::string, Record> records[2];
    std::set<std::string> waiting[2];
    uint64_t progress[2] = {}, lastWatch = 0;
    uint32_t bestDay = 0;
    uint8_t bestIndex = 255;
    std::set<std::string> listed;          // set aside, as the files say
    uint32_t listSequence = 0;
    bool listFull = false, filled = false, acceptedSinceRoom = false;
    std::map<uint32_t, uint64_t> taken;    // hours that the queue has accepted, and when
    uint64_t lastCaptureCheck = 0;
    std::set<std::string> refusedInRam;    // trends that the website refused before they were stored
    unsigned rejections = 0;               // trends given up since the last accepted one or start
    uint64_t heldTill = 0;                 // the full list held the stream until then
    struct Writes { unsigned uploader = 0, all = 0, failed = 0, reasons = 0; };
    std::map<unsigned, Writes> writes;     // per day
    // the path
    bool loraTurn = false, turnGood = false;
    adaptive::OfflineBackoff backoff{};
    uint64_t lastPath = 0, heldSince = 0, lastBeacon = 0;
} run;
bool tracing = false;

uint64_t now() { return run.booted + testMicros / 1000; }
void note(const std::string &text) { if (tracing) printf("  %s  %s\n", when(now()).c_str(), text.c_str()); }
uint32_t websiteUTC() { return START + uint32_t(now() / 1000); }
[[noreturn]] void broken(const char *check, const std::string &detail) { throw Broken{check, when(now()) + "  " + detail}; }

// ------------------------------------------------------------ the acquisition
// Core 1 in short: the clock guard, the hour gate with its queue and archive, and the
// checkpoint day with its NVS copy. The decisions are those of the shared headers.
// serviceGasArchive(), saveCaptures() and advanceCaptureDay() follow main.cpp.
struct Core1 {
    uint32_t utc = 0, sampleMs = 0, revision = 1, lastUTC = 0, lastMs = 0;
    bool clockKnown = false;
    // gas
    flow_meter::HourGate gate;
    flow_meter::PendingHours hours;
    uint32_t latestHour = 0, archiveRevision = 0, historyEnd = 0, lastStorageTry = 0;
    bool indexed = false, archiveOK = false, usable = false;
    flow_meter::Sample sample{};
    uint32_t captured = 0, receivedMs = 0;
    // power
    CaptureTracker log;
    CaptureDay pending{}, archived{};
    bool nvsOK = false, fsOK = false, loaded = false;
    uint32_t unreadDay = 0, lastSave = 0, lastPoll = 0, lastAdvance = 0, energyUTC = 0;
} core;
std::map<std::string, CaptureDay> nvs;
// The LoRa turn of core 1.
struct LoraTurn {
    adaptive::Sender sender;
    adaptive::Cursor cursor{};
    uint8_t cursorBank = 0;
    bool cursorKnown = false, cursorLoaded = false;
    struct { uint8_t bytes[lora_app::MAX_BYTES] = {}; uint8_t length = 0, index = 0; uint32_t day = 0, clockRevision = 0; uint64_t since = 0; } offer;
    UnreadableDays unreadable;
    uint32_t cursorTry = 0, lastScan = 0, scanDay = 0, observedClock = 0, observedRevision = 0, observedDay = 0;
    uint32_t keptDay = 0; // where a scan went on after a new archive revision
    uint64_t keptAt = 0;
    uint64_t progress = 0, answerAt = 0; // answerAt: the radio has the offer until then
} radio;

flow_meter::Sample meter() { // another value every second
    flow_meter::Sample s;
    s.total = 1000 + double(now() / 1000) * 0.01;
    s.standard = 10 + float(now() / 1000 % 997) * 0.5f;
    s.actual = 9;
    s.pressure = 101;
    s.temperature = 25;
    return s;
}
std::string normal(std::string body) { // without the registration
    const size_t at = body.find("station-");
    if (at != std::string::npos) body.erase(at, 10);
    return body;
}
void known(Stream stream, const Event &e, uint32_t captured) {
    Record &r = run.records[stream][e.id];
    const std::string body = normal(std::string(e.json, e.size));
    if (!r.body.empty()) {
        if (r.body != body) broken("a stored record keeps its value", std::string(e.id) + " changed in the archive");
        return;
    }
    r.body = body;
    r.captured = captured;
    r.day = e.day;
    r.index = e.index;
    r.since = now();
    const auto there = run.website.find(std::to_string(run.card) + " " + e.id);
    if (there != run.website.end() && there->second == body) ++r.stored; // a trend that left from RAM
    else run.waiting[stream].insert(e.id);
}
void settledRecord(Stream stream, const std::string &id) {
    run.waiting[stream].erase(id);
    run.progress[stream] = now();
}
void inspectDay(const CaptureDay &day) {
    for (unsigned i = 0; i < CAPTURE_COUNT; ++i) {
        Event e;
        if (checkpointUpload(day, i, "fort") == CheckpointUpload::Ready && checkpoint(day, i, binding, e)) known(STORED, e, day.points[i].capturedUTC);
    }
}
bool passed(const Record &r) { return run.bestDay && !later(r.day, r.index, run.bestDay, run.bestIndex); }
Run::Writes &writesToday() { return run.writes[unsigned(now() / DAY)]; }
// The rules let a position pass a day only while the flash reports a fault for it, and
// only after five failed attempts over at least one minute.
// The next record stays queued during an outage, so the fault can be over by then.
bool flashFaultSince(uint64_t since) {
    const uint32_t own = run.gas ? 2 : 4; // the files of the stored records
    for (const Happening &e : run.events)
        if (e.kind == FLASH_FAULT && (!e.target || e.target == own) && e.length >= MINUTE && e.at <= now() && e.at + e.length + HOUR >= since) return true;
    return false;
}
// A confirmed flash fault can take a day file out of the archive with its records.
bool fileHolds(const Record &r) {
    char name[32];
    if (run.gas) snprintf(name, sizeof(name), "/gh%u.bin", unsigned(r.day % flow_meter::RETENTION_DAYS));
    else if (!archivePath(r.day, false, name, sizeof(name))) return false;
    const auto file = flash.files.find(name);
    if (file == flash.files.end()) return false;
    const auto *bytes = reinterpret_cast<const uint8_t *>(file->second.data());
    if (!run.gas) {
        CaptureDay day;
        return decodeCaptureDay(bytes, file->second.size(), day) && day.number == r.day && day.points[r.index].status == CAPTURE_RECORDED;
    }
    flow_meter::HourlyDay day;
    uint8_t copy[flow_meter::HOURLY_DAY_BYTES];
    if (file->second.size() != sizeof(copy)) return false;
    memcpy(copy, bytes, sizeof(copy));
    return flow_meter::decodeHourlyDay(copy, day) && day.number == r.day && day.records[r.index].captured;
}
// The list of refused records as a start would read it.
void listChanged() {
    RefusedRecords list, bank;
    for (const char *path : {REFUSED_A, REFUSED_B, GAS_REFUSED_A, GAS_REFUSED_B}) {
        const auto file = flash.files.find(path);
        if (file == flash.files.end() || file->second.size() != REFUSED_SIZE) continue;
        if (decodeRefused(reinterpret_cast<const uint8_t *>(file->second.data()), cursorSlots(), bank) && bank.sequence > list.sequence) list = bank;
    }
    if (list.sequence < run.listSequence) broken("the newest list of refused records stays readable", std::to_string(list.sequence));
    if (list.sequence == run.listSequence) return;
    run.listSequence = list.sequence;
    std::set<std::string> next;
    for (const auto &item : run.records[STORED]) if (list.find(item.second.day, item.second.index) >= 0) next.insert(item.first);
    if (next.size() != list.count) broken("the list names records of the archive", std::to_string(list.count) + " entries");
    for (const std::string &id : run.listed) {
        Record &r = run.records[STORED][id];
        if (next.count(id) || r.delivered()) continue;
        if (flashFaultSince(r.since) && !fileHolds(r)) { r.skipped = true; continue; }
        if (!run.listFull || !run.acceptedSinceRoom || r.refused != 409) broken("only a full list gives up a record, and only a 409", id);
        run.acceptedSinceRoom = false;
        r.givenUp = true;
    }
    run.listed = next;
    run.listFull = list.count == REFUSED_LIMIT;
    run.filled |= run.listFull;
}
void positionChanged(const Cursor &c) {
    // Invariant 5.
    const std::string to = std::to_string(c.day) + "/" + std::to_string(c.index);
    if (run.bestDay && later(run.bestDay, run.bestIndex, c.day, c.index))
        broken("the position never goes back", "from " + std::to_string(run.bestDay) + "/" + std::to_string(run.bestIndex) + " to " + to);
    run.bestDay = c.day;
    run.bestIndex = c.index;
    for (const std::string &id : run.waiting[STORED]) {
        Record &r = run.records[STORED][id];
        if (!passed(r) || r.skipped || r.givenUp || run.listed.count(id)) continue;
        if (!flashFaultSince(r.since)) broken("the position never passes a waiting record", id + ", position " + to);
        r.skipped = true;
    }
    run.progress[STORED] = now();
}

// What a finished flash change means for the checks.
void flashChanged(const std::string &name) {
    const auto starts = [&](const char *text) { return !name.compare(0, strlen(text), text); };
    ++writesToday().all;
    if (starts("/iot_") || starts("/alora_") || starts("/gt")) ++writesToday().uploader;
    const auto found = flash.files.find(name);
    if (found == flash.files.end()) return;
    const size_t size = found->second.size();
    const uint8_t *bytes = reinterpret_cast<const uint8_t *>(found->second.data());
    if (starts("/gt")) {
        uint32_t day = 0, origin = 0;
        TrendKind kind;
        TrendPoint p;
        if (size < TREND_HEADER_BYTES + TREND_RECORD_BYTES || !decodeTrendHeader(bytes, day, origin) ||
            (size - TREND_HEADER_BYTES) % TREND_RECORD_BYTES || !decodeTrendRecord(bytes + size - TREND_RECORD_BYTES, day, kind, p)) return;
        Event e;
        if (kind == TrendKind::Capture) {
            if (!gasTrend(p.slot, p.captured, p.sample, binding, e)) broken("a stored trend can be sent", std::to_string(p.slot));
            e.day = p.slot / 86400;
            known(TREND, e, p.captured);
            ++writesToday().reasons;
            return;
        }
        gasTrend(p.slot, p.slot, p.sample, binding, e); // for the event ID
        Record &r = run.records[TREND][e.id];
        if (kind == TrendKind::Accepted && !r.delivered()) broken("a trend is marked as accepted only after a receipt", e.id);
        if (kind == TrendKind::Rejected && !r.refused) broken("a trend is given up only after a refusal", e.id);
        if (kind == TrendKind::Rejected && !r.rejected) {
            r.rejected = true;
            if (++run.rejections > 5) broken("at most five trends in a row are given up", e.id);
        }
        settledRecord(TREND, e.id);
        ++writesToday().reasons;
    } else if (starts("/gh") && size == flow_meter::HOURLY_DAY_BYTES) {
        uint8_t copy[flow_meter::HOURLY_DAY_BYTES];
        memcpy(copy, bytes, sizeof(copy));
        flow_meter::HourlyDay day;
        if (!flow_meter::decodeHourlyDay(copy, day)) return;
        for (unsigned i = 0; i < flow_meter::HOURS_PER_DAY; ++i) {
            Event e;
            if (day.records[i].captured && gasCheckpoint(flow_meter::hourAt(day.number, i), day.records[i], binding, e))
                known(STORED, e, day.records[i].captured);
        }
    } else if (starts("/c") && name != "/capture.pending" && captureRecordSize(size)) {
        CaptureDay day;
        if (decodeCaptureDay(bytes, size, day)) inspectDay(day);
    } else if (starts("/iot_refused_") || starts("/iot_gas_refused_")) {
        listChanged();
    } else if (starts("/alora_ack_") && size == adaptive::CURSOR_SIZE) {
        adaptive::Cursor c;
        if (!adaptive::decodeCursor(bytes, size, run.gas ? adaptive::STREAM_GAS : adaptive::STREAM_POWER, fingerprint, c)) return;
        for (const std::string &id : run.waiting[STORED]) {
            Record &r = run.records[STORED][id];
            if (later(r.day, r.index, c.day, c.index) || passed(r) || r.skipped || r.givenUp) continue;
            // Known limit of main.cpp: a scan goes on at a later day although a staged hour
            // has just reached an earlier one.
            if (run.gas && r.day < radio.keptDay && radio.keptAt >= r.since && radio.keptAt <= r.since + 5000) ++totals.passedStaged;
            else if (!flashFaultSince(r.since)) broken("the LoRa position never passes a waiting record", id);
            r.skipped = true;
        }
        run.progress[STORED] = now();
    } else if ((starts("/iot_ack_") || starts("/iot_gas_ack_")) && size == CURSOR_SIZE) {
        Cursor c;
        if (decodeCursor(bytes, cursorSlots(), c)) positionChanged(c);
    }
}
// The ring may only give up what the website would not take any more.
void trendFileRemoved(const std::string &name) {
    if (run.loraOnly) return; // trends do not go over LoRa
    const std::string &content = flash.files[name];
    uint32_t day = 0, origin = 0;
    if (content.size() < TREND_HEADER_BYTES || !decodeTrendHeader(reinterpret_cast<const uint8_t *>(content.data()), day, origin)) return;
    std::vector<std::string> gone;
    for (const std::string &id : run.waiting[TREND]) if (run.records[TREND][id].day == day) gone.push_back(id);
    for (const std::string &id : gone) {
        const int64_t age = int64_t(websiteUTC()) - run.records[TREND][id].captured;
        if (age < 13 * 86400) broken("no trend is deleted while it can be delivered", id + ", age " + std::to_string(age / 3600) + " h");
        ++totals.expired;
        settledRecord(TREND, id);
    }
}
int flashAccess(SoakFlash::Access access, const std::string &name, bool after) {
    const bool changes = access == SoakFlash::Write || access == SoakFlash::Rename || access == SoakFlash::Remove;
    if (after) {
        if (changes) flashChanged(name);
        if (run.cutIn > 0 && --run.cutIn == 0) { note("power cut after a change of " + name); throw Restart{}; }
        return 0;
    }
    if (changes && run.cutIn > 0 && --run.cutIn == 0) { note("power cut before a change of " + name); throw Restart{}; }
    for (const Happening &e : run.events) {
        if (e.kind != WRITES && e.kind != NO_FILE && e.kind != FLASH_FAULT) continue;
        if (!e.active(now()) || name.compare(0, strlen(PLACE[e.target].text), PLACE[e.target].text)) continue;
        if ((e.kind == NO_FILE || e.kind == FLASH_FAULT) && int(mix(run.seed ^ hashText(name), uint32_t(now()) + ++run.calls) % 100) >= e.amount) continue;
        if (e.kind == NO_FILE && (access == SoakFlash::Stat || access == SoakFlash::OpenRead || access == SoakFlash::OpenWrite)) return ENOMEM;
        if (e.kind == FLASH_FAULT && access == SoakFlash::Read) return EIO;
        const int error = e.kind != WRITES ? 0 : e.mode == 0 && access == SoakFlash::OpenWrite ? ENOSPC : e.mode == 1 && access == SoakFlash::Write ? -1 :
                          e.mode == 2 && (access == SoakFlash::Rename || access == SoakFlash::Remove) ? EIO : 0;
        if (error) ++writesToday().failed;
        if (error) return error;
    }
    if (access == SoakFlash::Remove && !name.compare(0, 3, "/gt") && flash.files.count(name)) trendFileRemoved(name);
    return 0;
}

// The capture day in NVS and LittleFS.
FileRead readCapture(const FilePath &path, CaptureDay &day) {
    StationFiles files;
    uint8_t bytes[CAPTURE_RECORD_SIZE];
    return readArchiveFile(files, path, bytes, [](size_t size) { return captureRecordSize(size); },
                           [&](const uint8_t *b, size_t size) { return decodeCaptureDay(b, size, day); });
}
FilePath capturePath(uint32_t day) {
    FilePath p;
    snprintf(p.text, sizeof(p.text), "/c%u.bin", unsigned(day));
    return p;
}
FileRead readCaptureDay(uint32_t day, CaptureDay &out) {
    if (testLockBusy) return FileRead::Unreadable;
    StationFiles files;
    uint8_t bytes[CAPTURE_RECORD_SIZE];
    CaptureDay staged;
    return readCaptureCopies(files, day, bytes, staged, out);
}
bool writeCaptureFile(const CaptureDay &day) {
    if (!day.number || testLockBusy) return false;
    StationFiles files;
    const FilePath temp("/capture.pending");
    CaptureDay staged;
    const FileRead before = readCapture(temp, staged);
    if (before == FileRead::Unreadable) return false;
    if (before == FileRead::Invalid && !preserveCorruptCaptureStaging(files, temp)) return false;
    if (before == FileRead::Valid) {
        const FilePath path = capturePath(staged.number);
        if (newerCaptureDay(staged, day) || !promoteCapture(files, temp, path, path + ".bak", staged, readCapture)) return false;
    }
    uint8_t bytes[CAPTURE_RECORD_SIZE], verify[CAPTURE_RECORD_SIZE];
    encodeCaptureDay(day, bytes);
    const FilePath path = capturePath(day.number);
    return writeChecked(files, temp, bytes, verify, sizeof(bytes)) && promoteCapture(files, temp, path, path + ".bak", day, readCapture);
}
bool sameDay(const CaptureDay &a, const CaptureDay &b) { return a.number == b.number && a.revision == b.revision && a.generation == b.generation; }
void saveCaptures() {
    if (!core.log.day.number) return;
    if (!sameDay(nvs["captures"], core.log.day)) {
        nvs["captures"] = core.log.day;
        ++writesToday().all;
        inspectDay(core.log.day);
    }
    core.nvsOK = true;
    core.fsOK = sameDay(core.archived, core.log.day) || writeCaptureFile(core.log.day);
    if (core.fsOK) core.archived = core.log.day;
    core.lastSave = millis();
}
void retryCaptureBacklog() {
    if (core.pending.number && writeCaptureFile(core.pending)) { nvs.erase("capture_prev"); core.pending = CaptureDay{}; }
}
void loadCaptures() {
    CaptureDay saved = nvs["captures"], archived;
    std::set<uint32_t> days;
    for (const auto &f : flash.files) {
        uint32_t day = 0;
        if (productionArchiveDay(f.first.c_str(), ArchiveNameKind::CaptureBinary, day)) days.insert(day);
    }
    const std::vector<uint32_t> newest(days.rbegin(), days.rend());
    uint32_t day = 0;
    const FileRead latest = latestCaptureDay(newest.data(), unsigned(newest.size()), readCaptureDay, archived, day);
    if (latest == FileRead::Valid && (!saved.number || newerCaptureDay(archived, saved))) saved = archived;
    if (latest == FileRead::Unreadable) core.unreadDay = day;
    if (readCapture(FilePath("/capture.pending"), archived) == FileRead::Valid && (!saved.number || newerCaptureDay(archived, saved))) saved = archived;
    if (nvs.count("capture_prev")) {
        core.pending = nvs["capture_prev"];
        if (!saved.number || newerCaptureDay(core.pending, saved)) saved = core.pending;
    }
    if (saved.number) { core.log.restore(saved); inspectDay(saved); }
    retryCaptureBacklog();
}
bool advanceCaptureDay(uint32_t number) {
    CaptureDay saved;
    if (core.log.day.number == number) {
        if (core.unreadDay == number && uint32_t(millis() - core.lastAdvance) >= 1000) {
            core.lastAdvance = millis();
            const FileRead result = readCaptureDay(number, saved);
            if (openCaptureDay(core.log, number, result, saved)) core.unreadDay = 0;
        }
        return true;
    }
    if (core.log.day.number > number || !validCaptureDayNumber(number)) return false;
    if (core.lastAdvance && uint32_t(millis() - core.lastAdvance) < 5000) return false;
    core.lastAdvance = millis();
    retryCaptureBacklog();
    if (core.log.day.number) {
        core.log.tick(captureTarget(core.log.day.number, CAPTURE_COUNT - 1) + CAPTURE_WINDOW + 1);
        saveCaptures();
        if (!core.fsOK) {
            if (!canRetainCaptureBeforeRollover(core.log.day.number, core.pending.number, false, true)) return false;
            nvs["capture_prev"] = core.pending = core.log.day;
        }
    }
    const FileRead result = readCaptureDay(number, saved);
    if (!openCaptureDay(core.log, number, result, saved)) { core.unreadDay = number; return false; }
    core.unreadDay = 0;
    saveCaptures();
    core.lastAdvance = 0;
    return true;
}
void acquirePower() {
    if (!core.loaded) { core.loaded = true; loadCaptures(); }
    if (core.utc) {
        advanceCaptureDay((core.utc + LOCAL_OFFSET) / 86400);
        if (core.unreadDay != core.log.day.number && core.log.tick(core.utc)) saveCaptures();
    }
    if (core.log.day.number && uint32_t(millis() - core.lastSave) >= 5000 && (!core.nvsOK || !core.fsOK || core.pending.number)) {
        retryCaptureBacklog();
        saveCaptures();
    }
    if (!core.utc || (!core.log.due(core.utc) && uint32_t(millis() - core.lastPoll) < 2000)) return;
    core.lastPoll = millis();
    CaptureSource source;
    source.baud = 9600;
    source.ptNum = source.ptDen = source.ct = 1;
    source.slave = 1;
    source.parity = 'N';
    core.energyUTC = core.utc;
    if (core.log.sample(core.utc, core.utc, uint32_t(1000 + now() / 1000), source)) saveCaptures();
}
void serviceGasArchive() {
    const uint32_t end = flow_meter::wholeHour(core.utc);
    if (core.hours.empty() && core.archiveOK && (!core.utc || core.historyEnd == end)) return;
    if (core.lastStorageTry && uint32_t(millis() - core.lastStorageTry) < 2000) return;
    core.lastStorageTry = millis();
    if (!core.indexed) {
        core.indexed = flow_meter::recoverHourlyArchive(filesystem, &core.latestHour);
        if (!core.indexed) return;
    }
    core.hours.skipArchived(core.latestHour);
    bool durable;
    if (core.hours.empty()) durable = flow_meter::recoverHourlyArchive(filesystem);
    else {
        const uint32_t hour = core.hours.hour();
        const bool ahead = flow_meter::hourAhead(hour, core.utc, 0, status.rawClockSkewKnown && status.clockSkewRevision == core.revision,
                                                 status.rawClockSkewSeconds);
        const auto saved = ahead ? flow_meter::HourlySave::Refused : flow_meter::saveHourlyRecord(filesystem, hour, core.hours.record());
        durable = saved == flow_meter::HourlySave::Saved;
        core.hours.result(saved);
        if (durable) { core.latestHour = hour; ++core.archiveRevision; }
    }
    core.usable = core.archiveOK = durable;
    core.historyEnd = end;
}
void acquireGas() {
    core.captured = core.utc;
    core.receivedMs = millis();
    core.sample = meter();
    if (core.gate.due(core.utc)) {
        const uint32_t hour = core.gate.begin(core.utc);
        if (hour > core.latestHour && flow_meter::admitted(hour, core.utc, core.utc)) {
            flow_meter::HourlyRecord r;
            r.started = r.captured = core.utc;
            r.sample = core.sample;
            if (core.hours.push(hour, r)) { core.lastStorageTry = 0; run.taken[hour] = now(); }
        }
    }
    serviceGasArchive();
}
void acquire() {
    uint32_t utc = run.clockLost ? 0 : uint32_t(int64_t(websiteUTC()) + run.ahead);
    uint32_t retained = std::max(core.log.day.number, core.pending.number);
    if (core.latestHour) retained = std::max(retained, (core.latestHour + LOCAL_OFFSET) / 86400);
    if (utc && !protectsRecordedDay(utc, LOCAL_OFFSET, retained)) utc = 0;
    bool changed = (utc != 0) != core.clockKnown;
    if (utc && core.clockKnown) {
        const int64_t delta = int64_t(utc) - core.lastUTC, elapsed = (millis() - core.lastMs) / 1000;
        changed = delta < 0 || llabs(delta - elapsed) > 2;
    }
    if (changed) { core.gate.interrupt(); core.log.interrupt(); ++core.revision; run.clockSince = now(); }
    core.clockKnown = utc != 0;
    if (utc) { core.lastUTC = utc; core.lastMs = core.sampleMs = millis(); }
    core.utc = utc;
    if (run.gas) acquireGas();
    else acquirePower();
}

// The list of records comes from the files of the station. These checks notice a record
// that never gets there: what the queue took, and what a calm hour has to give.
bool storageFault(const Happening &e) { return e.kind == WRITES || e.kind == NO_FILE || e.kind == FLASH_FAULT || e.kind == LOCK; }
bool inArchive(uint32_t day, unsigned index) {
    for (const auto &item : run.records[STORED]) if (item.second.day == day && item.second.index == index) return true;
    return false;
}
bool clockWasAhead(uint32_t utc) { // an earlier wrong clock has reached this time
    for (const Happening &e : run.events)
        if (e.kind == CLOCK && e.amount > 0 && e.at <= now() &&
            int64_t(START) + int64_t((e.at + e.length) / 1000) + e.amount >= int64_t(utc)) return true;
    return false;
}
// An hour that the queue took is in the archive, or it was still in RAM at a restart.
void checkTaken(bool restart) {
    for (const auto &item : run.taken) {
        const uint32_t hour = item.first;
        if (inArchive(hour / 86400, hour / 3600 % 24)) continue;
        if (!core.hours.empty() && hour >= core.hours.hour()) { totals.lostInRam += restart; continue; }
        bool excused = false;
        for (const Happening &e : run.events)
            excused |= e.at <= now() && (e.kind == CLOCK || (storageFault(e) && e.at + e.length >= item.second));
        if (!excused) broken("a captured hour reaches the archive", std::to_string(hour));
    }
    if (restart) run.taken.clear();
}
// Known limit: writes that end short for a long time fill the trend file of the day with
// damaged records. Later points of that UTC day are then in RAM only.
bool trendFileFull(uint32_t slot) {
    char name[16];
    snprintf(name, sizeof(name), "/gt%u.bin", unsigned(slot / 86400 % TREND_RING_DAYS));
    const auto file = flash.files.find(name);
    return file != flash.files.end() && file->second.size() >= TREND_HEADER_BYTES + (TREND_FILE_RECORDS_MAX - 1) * TREND_RECORD_BYTES;
}
void checkCaptured() {
    if (now() - run.lastCaptureCheck < MINUTE) return;
    run.lastCaptureCheck = now();
    if (!core.utc) return;
    // The network plays no part here: a capture during an outage has to be stored as well.
    uint64_t quiet = std::max(run.clockSince, run.booted);
    for (const Happening &e : run.events)
        if ((storageFault(e) || e.kind == CLOCK || e.kind == NO_CLOCK) && e.at <= now()) quiet = std::max(quiet, e.at + e.length + 2 * MINUTE);
    if (quiet > now()) return;
    const auto calm = [&](uint32_t target) {
        return target > START && uint64_t(target - START) * 1000 >= quiet + 3 * MINUTE &&
               core.utc >= target + 300 && core.utc < target + 3600 && !clockWasAhead(target);
    };
    if (run.gas) {
        const uint32_t hour = (core.utc - 300) / 3600 * 3600, slot = trendSlot(core.utc - 300);
        if (calm(hour)) {
            ++totals.checkedCaptures;
            if (!inArchive(hour / 86400, hour / 3600 % 24)) broken("every hour of a calm time is stored", std::to_string(hour));
        }
        if (!run.loraTurn && calm(slot)) {
            Event e;
            gasTrend(slot, slot, core.sample, binding, e);
            ++totals.checkedCaptures;
            // On the full hour the flash waits 20 s, so a point is sent first. After a refusal
            // it is given up as one of the five without a file.
            const bool givenUp = slot % 3600 == 0 && run.refusedInRam.count(e.id);
            if (!givenUp && !run.records[TREND].count(e.id) && !run.website.count(std::to_string(run.card) + " " + e.id)) {
                if (trendFileFull(slot)) ++totals.fullTrendFile;
                else broken("every trend of a calm time is stored", e.id);
            }
        }
    } else {
        const uint32_t day = (core.utc + LOCAL_OFFSET) / 86400;
        for (unsigned i = 0; i < CAPTURE_COUNT; ++i) if (calm(captureTarget(day, i))) {
            ++totals.checkedCaptures;
            if (!inArchive(day, i)) broken("every checkpoint of a calm time is stored", std::to_string(day) + "/" + std::to_string(i));
        }
    }
}

// ----------------------------------------------------------------- time passes
void renewFaults() {
    const uint64_t t = now();
    run.wifi = !run.loraOnly;
    run.gateway = run.loraOnly || (run.lora && run.seed % 4 == 0);
    run.clockLost = run.noMemory = run.watched = testLockBusy = false;
    run.ahead = 0;
    bool clear = true;
    run.nextEdge = UINT64_MAX;
    for (size_t i = 0; i < run.events.size(); ++i) {
        const Happening &e = run.events[i];
        for (uint64_t edge : {e.at, e.at + e.length}) if (edge > t) run.nextEdge = std::min(run.nextEdge, edge);
        if (e.active(t)) {
            if (e.kind == WIFI) run.wifi = false;
            if (e.kind == NO_GATEWAY) run.gateway = false;
            if (e.kind == NO_CLOCK) run.clockLost = true;
            if (e.kind == CLOCK) run.ahead = e.amount;
            if (e.kind == LOCK) testLockBusy = true;
            if (e.kind == MEMORY) run.noMemory = true;
            if (e.kind == WATCH) run.watched = true;
            if (e.kind != WATCH && e.kind != REFUSE) clear = false;
        }
        if (t < e.at || run.spent[i] || (e.kind != RESTART && e.kind != CUT && e.kind != CARD)) continue;
        run.spent[i] = true;
        note(describe(e));
        if (e.kind == CUT) { run.cutIn = e.amount; continue; }
        if (e.kind == CARD) ++run.card;
        run.nextEdge = 0; // the rest of the list after the start
        throw Restart{};
    }
    if (clear && !run.faultless) run.healthySince = t;
    run.faultless = clear;
}
bool stillRefused(const std::string &id) {
    const auto found = run.refusing.find(id);
    return found != run.refusing.end() && (run.events[found->second].target || run.events[found->second].active(now()));
}
// The rule for a full list: a website that refuses one more record holds the stream.
bool heldByFullList() {
    if (!run.listFull) return false;
    for (const auto &item : run.refusing) // also a record that has already arrived over LoRa
        if (stillRefused(item.first) && !run.listed.count(item.first) && !passed(run.records[STORED][item.first])) return true;
    return false;
}
constexpr uint64_t PATIENCE = 20 * MINUTE; // more than the longest wait of the uploader, 15 min
bool due(Stream stream, const Record &r) { // on the correct clock, for some time
    return !r.delivered() && int64_t(websiteUTC()) - r.captured >= int64_t(PATIENCE / 1000) && now() - r.since >= PATIENCE &&
           (stream == STORED || !r.rejected);
}
void watchStreams() {
    if (now() - run.lastWatch < MINUTE) return;
    run.lastWatch = now();
    if (!run.faultless || (run.loraTurn && !run.loraOnly) || !core.utc) return;
    const uint64_t quiet = std::max(std::max(run.healthySince, run.clockSince), run.booted);
    if (now() - quiet >= PATIENCE && (run.gas ? !core.archiveOK || !core.hours.empty() : !core.nvsOK || !core.fsOK || core.pending.number)) {
        std::string names;
        for (const auto &f : flash.files) if (f.first.find("pending") != std::string::npos) names += " " + f.first;
        broken("the archive takes records again after a fault", "files:" + names);
    }
    // Invariant 2.
    for (Stream stream : {STORED, TREND}) {
        if (stream == TREND && run.loraOnly) continue;
        if (stream == STORED && heldByFullList()) run.heldTill = now();
        if (now() - std::max(std::max(quiet, run.progress[stream]), stream == STORED ? run.heldTill : 0) < PATIENCE) continue;
        for (const std::string &id : run.waiting[stream]) {
            const Record &r = run.records[stream][id];
            if (due(stream, r) && !passed(r) && !r.skipped)
                broken("no stream stands still", std::string(STREAM[stream]) + " " + id + " waits, status " + status.error + "/" + status.archiveError);
        }
    }
}
// serviceAdaptiveLoRa(), selectAdaptiveDurable() and the cursor calls of main.cpp for
// stored records. The rules themselves are those of the shared headers.
const char *radioCursorPath(uint8_t bank) {
    if (run.gas) return bank ? "/alora_ack_gas_b.bin" : "/alora_ack_gas_a.bin";
    return bank ? "/alora_ack_power_b.bin" : "/alora_ack_power_a.bin";
}
uint8_t radioStream() { return run.gas ? adaptive::STREAM_GAS : adaptive::STREAM_POWER; }
bool loadRadioCursor() {
    radio.cursorKnown = false;
    if (testLockBusy) return false;
    StationFiles files;
    const char *const paths[2] = {radioCursorPath(0), radioCursorPath(1)};
    adaptive::Cursor banks[2];
    FileRead result[2];
    if (!readCursorBanks<adaptive::CURSOR_SIZE>(files, paths, [](const uint8_t *bytes, adaptive::Cursor &out) {
            return adaptive::decodeCursor(bytes, adaptive::CURSOR_SIZE, radioStream(), fingerprint, out); }, banks, result)) return false;
    const bool a = result[0] == FileRead::Valid, b = result[1] == FileRead::Valid;
    radio.cursorKnown = a || b;
    radio.cursorBank = a && (!b || int32_t(banks[0].sequence - banks[1].sequence) >= 0) ? 0 : 1;
    if (radio.cursorKnown) radio.cursor = banks[radio.cursorBank];
    return true;
}
bool saveRadioCursor(uint32_t day, uint8_t index) {
    adaptive::Cursor next;
    next.stream = radioStream();
    next.day = day;
    next.index = index;
    next.identity = fingerprint;
    next.sequence = radio.cursorKnown ? radio.cursor.sequence + 1 : 1;
    const uint8_t bank = radio.cursorKnown ? radio.cursorBank ^ 1 : 0;
    uint8_t bytes[adaptive::CURSOR_SIZE], verify[adaptive::CURSOR_SIZE];
    StationFiles files;
    if (!adaptive::encodeCursor(next, bytes) || testLockBusy || !writeChecked(files, FilePath(radioCursorPath(bank)), bytes, verify, sizeof(bytes))) return false;
    radio.cursor = next;
    radio.cursorBank = bank;
    return radio.cursorKnown = true;
}
Status published;
void selectForRadio() {
    if (!core.utc) return;
    auto &offer = radio.offer;
    offer.clockRevision = core.revision;
    Position own, https;
    own.day = radio.cursor.day;
    own.index = radio.cursor.index;
    own.known = radio.cursorKnown;
    https.day = published.lastAckDay;
    https.index = published.lastAckSlot;
    https.known = published.cursorVerified;
    own.gas = https.gas = run.gas;
    const Position from = loraStart(own, https);
    const uint32_t latest = run.gas ? core.utc / 86400 : core.log.day.number;
    if (!latest) return;
    const uint32_t retained = run.gas ? latest - flow_meter::RETENTION_DAYS + 1 : latest > 30 ? latest - 30 : 1;
    const uint32_t earliest = from.known ? std::max(from.day, retained) : retained;
    const uint32_t day = radio.scanDay >= earliest && radio.scanDay <= latest ? radio.scanDay : earliest;
    radio.scanDay = 0;
    flow_meter::HourlyDay hours;
    CaptureDay points;
    FileRead result = FileRead::Valid;
    if (run.gas) result = flow_meter::readHourlyDay(filesystem, day, hours);
    else if (day == core.log.day.number && (core.nvsOK || core.fsOK)) points = core.log.day;
    else if (day == core.pending.number) points = core.pending;
    else {
        uint8_t bytes[CAPTURE_RECORD_SIZE];
        StationFiles files;
        result = testLockBusy ? FileRead::Unreadable : readCaptureArchive(files, day, bytes, points);
    }
    bool skipped = false;
    const DayStep step = dayStep(result, day, radio.unreadable, skipped);
    if (step == DayStep::Next) radio.scanDay = nextScanDay(day, latest);
    if (step != DayStep::Use) return;
    for (unsigned i = 0; i < (run.gas ? flow_meter::HOURS_PER_DAY : unsigned(CAPTURE_COUNT)); ++i) {
        const uint32_t captured = run.gas ? hours.records[i].captured : points.points[i].capturedUTC;
        const LoraPick pick = loraPick(from, day, uint8_t(i), captured, core.utc);
        if (pick == LoraPick::Next || (!run.gas && checkpointUpload(points, i, "fort") != CheckpointUpload::Ready)) continue;
        if (pick == LoraPick::Wait) return;
        lora_app::Record r;
        r.index = uint8_t(i);
        r.key = day;
        r.captured = captured;
        if (run.gas) {
            r.kind = lora_app::GAS_HOURLY;
            r.profile = lora_app::GAS_PROFILE;
            r.started = hours.records[i].started;
            r.gas = hours.records[i].sample;
        } else {
            r.kind = lora_app::POWER_CHECKPOINT;
            r.profile = points.points[i].source.profile;
            r.started = points.points[i].startedUTC;
            r.energy = points.points[i].energy;
        }
        const size_t length = lora_app::encode(r, offer.bytes);
        if (!length) broken("a stored record can be sent over LoRa", std::to_string(day) + "/" + std::to_string(i));
        offer.day = day;
        offer.index = uint8_t(i);
        offer.length = uint8_t(length);
        offer.since = durableWaitStart(adaptive::durableWaitSince(uptimeMs(), core.utc, captured), radio.progress);
        return;
    }
    radio.scanDay = nextScanDay(day, latest);
}
// By the clock of the station itself. A step during the request is not its mistake.
void checkNotFromFuture(const std::string &id, uint32_t captured) {
    if (core.utc && captured > core.utc && now() - run.clockSince > MINUTE) broken("no record from the future is offered", id);
}
// The Gateway keeps what it accepted and brings it to the website.
void gatewayAccepts(const uint8_t *bytes, size_t length) {
    lora_app::Record sent;
    if (!lora_app::decode(bytes, length, sent)) broken("the Gateway can read a record", std::to_string(length));
    for (auto &item : run.records[STORED]) {
        Record &r = item.second;
        if (r.day != sent.key || r.index != sent.index) continue;
        checkNotFromFuture(item.first, sent.captured);
        Event e;
        if (!lora_app::toWebsiteEvent(sent, binding, e) || normal(std::string(e.json, e.size)) != r.body)
            broken("a record arrives with its own value", item.first + " over LoRa");
        run.website[std::to_string(run.card) + " " + item.first] = r.body;
        if (sent.captured > websiteUTC()) ++totals.fromFuture;
        if (!r.stored++) { ++totals.overLora; settledRecord(STORED, item.first); }
        ++writesToday().reasons;
        note("Gateway accepts " + item.first);
        return;
    }
    broken("only records of the archive are sent", "over LoRa");
}
void serviceRadio() {
    if (!run.loraTurn) return;
    const uint32_t ms = millis();
    adaptive::Sender &sender = radio.sender;
    const bool window = run.gas ? core.utc && flow_meter::hourWindowProtected(core.utc) : core.utc && core.log.urgent(core.utc);
    if (radio.answerAt && now() >= radio.answerAt) {
        radio.answerAt = 0;
        const unsigned luck = mix(run.seed, uint32_t(now())) % 10; // an offer or its receipt can be lost
        if (run.gateway && luck) gatewayAccepts(sender.pending.bytes, sender.pending.length);
        sender.onResult(sender.pending.id, run.gateway && luck > 1 ? adaptive::RESULT_ACCEPTED : adaptive::RESULT_MISSING, ms);
    }
    if (!window && sender.cursorSaveDue(ms)) {
        if (saveRadioCursor(sender.pending.day, sender.pending.index)) { sender.cursorSaved(); radio.progress = uptimeMs(); radio.lastScan = 0; }
        else sender.cursorSaveFailed(ms);
    }
    if (sender.chosenUnderOtherClock(core.revision)) sender.abandon();
    if (radio.observedClock != core.revision) { radio.observedClock = core.revision; radio.offer.length = 0; radio.lastScan = radio.scanDay = 0; }
    if (!window && !radio.cursorLoaded && (!radio.cursorTry || uint32_t(ms - radio.cursorTry) >= 1000)) {
        radio.cursorTry = ms ? ms : 1;
        radio.cursorLoaded = loadRadioCursor();
    }
    const uint32_t revision = run.gas ? core.archiveRevision : core.log.day.revision, day = run.gas ? core.utc / 86400 : core.log.day.number;
    if (revision != radio.observedRevision || day != radio.observedDay) {
        radio.observedRevision = revision; radio.observedDay = day; radio.lastScan = 0;
        if (radio.scanDay) { radio.keptDay = radio.scanDay; radio.keptAt = now(); }
    }
    if (run.gateway && !radio.offer.length && sender.canSelect() && !window && radio.cursorLoaded &&
        (radio.scanDay || !radio.lastScan || uint32_t(ms - radio.lastScan) >= 15000)) {
        radio.lastScan = ms ? ms : 1;
        selectForRadio();
    }
    auto &offer = radio.offer;
    if (run.gateway && !window && offer.length &&
        sender.begin(adaptive::KIND_DURABLE, radioStream(), offer.day, offer.index, offer.bytes, offer.length, offer.clockRevision)) offer.length = 0;
    if (run.gateway && sender.readyToOffer(ms)) { sender.offeredNow(); radio.answerAt = now() + 3000 + mix(run.seed, ms) % 20000; }
}
void choosePath() {
    if (run.gateway) run.lastBeacon = uptimeMs();
    if (!run.lora || run.loraOnly || now() - run.lastPath < 5000) return;
    run.lastPath = now();
    const uint64_t up = uptimeMs(), window = adaptive::transportFailureWindow(run.backoff);
    using adaptive::TransportSwitch;
    TransportSwitch next;
    if (run.loraTurn) {
        const auto &p = radio.sender.pending;
        const bool waiting = radio.offer.length || (p.active && !p.saving);
        if (adaptive::loraTurnSuccess(up, run.lastBeacon, waiting, radio.offer.since)) { run.turnGood = true; run.backoff = {}; }
        next = adaptive::leaveLoRa(up, run.lastBeacon, waiting, radio.offer.since, true, window);
    } else {
        if (published.lastTransportSuccessMs) { run.backoff = {}; run.turnGood = true; }
        next = adaptive::leaveWifi(up, published.lastTransportSuccessMs, true, published.durableWaiting, published.durableSinceMs, window);
        // Invariant 3.
        if (next != TransportSwitch::Stay && run.faultless && core.utc && now() - std::max(run.healthySince, run.clockSince) >= PATIENCE)
            broken("no change of the path while the website is healthy", std::string("status ") + published.error + "/" + published.archiveError +
                   (next == TransportSwitch::DurableWaiting ? ", record waiting" : ", no contact"));
    }
    if (next == TransportSwitch::Stay) { run.heldSince = 0; return; }
    if (!run.heldSince) run.heldSince = now();
    if (flow_meter::restartHeld(run.gas, core.utc, !core.hours.empty(), now() - run.heldSince)) return;
    run.backoff = adaptive::finishTransportTurn(run.backoff, run.loraTurn ? adaptive::Transport::LoRa : adaptive::Transport::Https, run.turnGood);
    run.loraTurn = !run.loraTurn;
    ++totals.changes;
    note(run.loraTurn ? "change to LoRa" : "change to Wi-Fi");
    throw Restart{};
}
void pass(uint64_t ms) {
    while (ms) {
        const uint64_t step = std::min<uint64_t>(ms, 1000);
        testMicros += step * 1000;
        ms -= step;
        if (now() >= run.nextEdge) renewFaults();
        if (now() >= run.stop) throw Finished{};
        if (now() >= run.end) {
            // A clock that was days ahead: the station waits for the recorded day.
            if ((core.utc && now() - run.clockSince >= 8 * HOUR) || now() >= run.end + 4 * DAY) throw Finished{};
        }
        acquire();
        serviceRadio();
        choosePath();
        watchStreams();
        checkCaptured();
    }
}

// ----------------------------------------------------------------- the website
struct Reply { int http = 0; std::string body; int retryAfter = 0; esp_err_t transport = ESP_OK; };
std::string valueOf(const std::string &json, const char *key) {
    const std::string mark = std::string("\"") + key + "\":\"";
    const size_t at = json.find(mark);
    return at == std::string::npos ? "" : json.substr(at + mark.size(), json.find('"', at + mark.size()) - at - mark.size());
}
Reply refusal(const Mode &m) {
    Reply r;
    r.http = m.http;
    if (*m.text) r.body = std::string("{\"error\":\"") + m.text + "\"}";
    r.retryAfter = m.retryAfter;
    return r;
}
Reply noAnswer(esp_err_t error = ESP_FAIL) { Reply r; r.transport = error; return r; }
// The rules of the website: one body per event ID and registration.
Reply take(Stream stream, const std::string &id, const std::string &json) {
    Reply r;
    r.http = 200;
    const uint32_t lease = run.watched ? websiteUTC() + 30 : 0;
    if (stream == BEAT) {
        char text[21];
        utcText(websiteUTC(), text);
        r.body = std::string("{\"event_type\":\"heartbeat\",\"device_id\":\"") + binding.device + "\",\"live_until_utc\":" + std::to_string(lease) +
                 ",\"live_interval_seconds\":2,\"heartbeat_interval_seconds\":60,\"server_time\":\"" + text + "\"}";
        return r;
    }
    uint32_t captured = 0;
    if (!parseIsoUtc(valueOf(json, "captured_at").c_str(), captured) || captured > websiteUTC() + 300) return refusal(MODE[0]);
    if (stream == LIVE && run.gas) {
        r.body = std::string("{\"event_type\":\"live\",\"device_id\":\"") + binding.device + "\",\"live_until_utc\":" + std::to_string(lease) + "}";
        return r;
    }
    if (stream == TREND && captured + TREND_MAX_AGE_SECONDS < websiteUTC()) return refusal({409, "TREND_EXPIRED", 0, ""});
    r.body = "{\"event_id\":\"" + id + "\"}";
    if (stream == LIVE) { r.http = 201; return r; }
    const std::string body = normal(json), key = std::to_string(run.card) + " " + id;
    const auto previous = run.website.find(key);
    if (previous != run.website.end()) {
        if (previous->second != body && stream == STORED) broken("an event ID keeps its body", id);
        if (previous->second != body) { ++totals.conflicts; return refusal(MODE[1]); }
        ++totals.duplicates;
        return r;
    }
    r.http = 201;
    run.website[key] = body;
    ++(stream == STORED ? totals.records : totals.trends);
    const auto found = run.records[stream].find(id);
    if (found == run.records[stream].end()) { // a trend can leave before it is in flash
        if (stream == STORED) broken("only records of the archive are sent", id);
        return r;
    }
    // Invariant 1: with its own value.
    if (found->second.body != body && stream == STORED) broken("a record arrives with its own value", id);
    if (found->second.body != body) return r;
    if (++found->second.stored > 1) ++totals.repeated; // the receipt for the old registration was lost
    settledRecord(stream, id);
    return r;
}
Reply websiteAnswer(const std::string &json) {
    const std::string id = valueOf(json, "event_id"), type = valueOf(json, "event_type");
    const Stream stream = type == "heartbeat" ? BEAT : type == "checkpoint" ? STORED : type == "trend" ? TREND : LIVE;
    const auto say = [&](const Reply &r, const char *what) {
        const bool taken = r.http == 200 || r.http == 201;
        if (stream == STORED && taken && !run.listed.count(id)) run.acceptedSinceRoom = true;
        if (stream == STORED && r.http) writesToday().reasons += taken ? 1 : 2; // the position, and the list
        if (stream == TREND && taken) run.rejections = 0;
        note(std::string(STREAM[stream]) + " " + id + " -> " + std::to_string(r.http) + " " + what);
        if (stream <= TREND && (r.http == 400 || r.http == 409 || r.http == 413)) {
            const auto found = run.records[stream].find(id);
            if (stream == TREND && found == run.records[stream].end()) run.refusedInRam.insert(id);
            if (found != run.records[stream].end()) found->second.refused = r.http;
        }
        return r;
    };
    if (stream == STORED) {
        const auto found = run.records[STORED].find(id);
        if (found != run.records[STORED].end()) checkNotFromFuture(id, found->second.captured);
    }
    if (stream == STORED && !run.refusing.count(id)) {
        for (size_t i = 0; i < run.events.size(); ++i) {
            const Happening &e = run.events[i];
            if (e.kind != REFUSE || !e.active(now()) || run.refusedBy[i] >= e.amount) continue;
            ++run.refusedBy[i];
            run.refusing[id] = i;
            break;
        }
    }
    if (stream == STORED && stillRefused(id)) return say(refusal(MODE[run.events[run.refusing[id]].mode]), "for this record");
    for (const Happening &e : run.events) {
        if (e.kind != SITE || !e.active(now()) || !(e.target >> stream & 1)) continue;
        if (int(mix(run.seed ^ hashText(id), uint32_t(now())) % 100) >= e.amount) continue;
        const Mode &m = MODE[e.mode];
        if (m.http == STORED_THEN_CUT) {
            const Reply r = take(stream, id, json);
            return r.http < 300 ? say(noAnswer(), m.what) : say(r, "website");
        }
        if (m.http == NO_MEMORY) return say(noAnswer(ESP_ERR_NO_MEM), m.what);
        if (m.http == SILENT) return say(noAnswer(), m.what);
        if (m.http == PORTAL) { Reply r; r.http = 200; r.body = "<html></html>"; return say(r, m.what); }
        return say(refusal(m), m.what);
    }
    return say(take(stream, id, json), "website");
}

// ---------------------------------------------------------------------- starts
void boot() { // nothing in RAM survives
    if (now()) run.booted = now() + 5000;
    testMicros = 0;
    ++totals.starts;
    stationFaults() = FaultLog();
    flash.handles.clear();
    core = Core1{};
    radio = LoraTurn{};
    run.lastBeacon = 0;
    status = Status{};
    status.enabled = true;
    published = status;
    statusQ = &published;
    filesystem = &flash;
    mounted = true;
    binding = Binding{};
    snprintf(binding.device, sizeof(binding.device), "station-%02u", run.card % 100);
    snprintf(binding.meter, sizeof(binding.meter), "meter-01");
    snprintf(binding.profile, sizeof(binding.profile), "%s", run.gas ? flow_meter::PROFILE_KEY : "fort");
    fingerprint = bindingFingerprint(binding);
    ack = Cursor{};
    readingRetry = heartbeatRetry = RetryState{};
    durableRefusal = heartbeatRefusal = Refusal{};
    serverRateLimitUntil = localRetryAt = outstandingCreatedAt = 0;
    pendingManualUTC = outstandingManualUTC = servedManualUTC = refusedManualUTC = 0;
    bootId = adaptive::httpsBootId(mix(run.seed, uint32_t(run.booted)));
    liveSequence = lastSend = lastLive = lastHeartbeatAttempt = observedClockRevision = 0;
    gasHeartbeatSeconds = GAS_HEARTBEAT_DEFAULT;
    gasLiveSeconds = GAS_LIVE_DEFAULT;
    gasLiveUntil = lastGasLiveAttempt = 0;
    outstandingLive = Event{};
    hasOutstandingLive = heartbeatAcceptedThisBoot = rawSkewKnown = readingAuthPaused = lastDeferred = false;
    rawSkew = 0;
    lastTrendHttp = 0;
    lastTrendPost = PostResult{};
    unreadable = UnreadableDays{};
    answerError[0] = 0;
    refusedRecords = RefusedRecords{};
    refusedKnown = offeringRefused = false;
    run.lastPath = run.heldSince = 0;
    run.turnGood = false;
    run.rejections = 0;
    run.cutIn = -1;
    suspendedForLoRa = run.loraTurn;
    note(run.loraTurn ? "start, LoRa turn" : "start");
}

struct Result { std::string check, detail; uint64_t at; };
void finalChecks() {
    // Invariant 1. The website was healthy for hours, so everything must be there.
    const bool held = heldByFullList();
    checkTaken(false);
    if (held) ++totals.held;
    for (Stream stream : {STORED, TREND}) if (stream == STORED || !run.loraOnly) for (const auto &item : run.records[stream]) {
        const Record &r = item.second;
        if (stream == TREND && r.rejected && !r.delivered()) { ++totals.refusedTrends; continue; }
        if (!due(stream, r)) { totals.future += !r.delivered() && r.captured > websiteUTC(); continue; }
        if (stream == STORED && held && !passed(r)) continue;
        if (r.skipped) { ++totals.skipped; continue; }
        if (r.givenUp) { ++totals.givenUp; continue; }
        // The website has changed its mind about the others, so an offer has succeeded.
        if (run.listed.count(item.first) && stillRefused(item.first)) { ++totals.setAside; continue; }
        broken("every record arrives", item.first + " is missing, status " + status.error + "/" + status.archiveError);
    }
    // Invariant 4. Without a storage fault every change has its reason: one for a
    // captured or answered trend and for an accepted record, two for a refused one.
    // A start can repeat a few. Core 1 has its own, 24 hours or 10 checkpoints a day.
    for (const auto &day : run.writes) {
        const Run::Writes &w = day.second;
        bool storageFault = false;
        for (const Happening &e : run.events)
            if (e.kind == WRITES || e.kind == NO_FILE || e.kind == FLASH_FAULT || e.kind == LOCK || e.kind == CUT)
                storageFault |= e.at / DAY <= day.first && (e.at + e.length + HOUR) / DAY >= day.first;
        if (!storageFault && (w.uploader > w.reasons + 10 || w.all > w.uploader + 300))
            broken("the flash changes of a day have their reasons", "day " + std::to_string(day.first) + ": uploader " + std::to_string(w.uploader) +
                   " for " + std::to_string(w.reasons) + ", all " + std::to_string(w.all));
        if (!storageFault) totals.quietWrites = std::max(totals.quietWrites, w.all);
        totals.uploadWrites = std::max(totals.uploadWrites, w.uploader);
        totals.allWrites = std::max(totals.allWrites, w.all);
        totals.failedWrites = std::max(totals.failedWrites, w.failed);
    }
}
Result play(bool gas, uint32_t seed, const std::vector<Happening> &events, uint64_t faultsEnd, uint64_t stop = UINT64_MAX) {
    run = Run{};
    run.gas = gas;
    run.lora = seed % 2 == 0;
    run.loraOnly = seed % 4 == 3; // no Wi-Fi at all
    run.loraTurn = run.loraOnly;
    run.seed = seed;
    run.events = events;
    run.spent.assign(events.size(), false);
    run.end = faultsEnd + 14 * HOUR;
    run.stop = stop;
    flash = SoakFlash();
    flash.access = flashAccess;
    nvs.clear();
    testMicros = 0;
    Result result{};
    const Totals before = totals;
    boot();
    for (bool running = true; running;) {
        try {
            renewFaults();
            worker(nullptr);
        } catch (const Restart &) {
            try { checkTaken(true); } catch (const Broken &b) { result = {b.check, b.detail, now()}; break; }
            boot();
        }
        catch (const Finished &) { running = false; }
        catch (const Broken &b) { result = {b.check, b.detail, now()}; running = false; }
    }
    if (result.check.empty() && now() < run.stop) try { finalChecks(); } catch (const Broken &b) { result = {b.check, b.detail, now()}; }
    const double days = totals.days + double(now()) / double(DAY);
    if (!result.check.empty()) totals = before;
    totals.days = days;
    return result;
}

// ------------------------------------------------------------------- the seeds
std::vector<Happening> plan(uint32_t seed, bool gas, unsigned days) {
    Random r{mix(seed, gas ? 77 : 78), 0};
    const uint64_t LENGTH[] = {10 * SECOND, MINUTE, 5 * MINUTE, 12 * MINUTE, 30 * MINUTE, 2 * HOUR, 6 * HOUR};
    const int32_t STEP[] = {3, 15, 60, 200, 290, 400, 3600, 7200, 20000, 90000};
    std::vector<Happening> out;
    for (uint64_t t = r.below(6 * HOUR); t < days * DAY; t += r.below(r.below(3) ? 90 * MINUTE : 12 * HOUR)) {
        Happening e;
        e.at = t;
        const uint64_t length = r.pick(LENGTH);
        e.length = length / 2 + r.below(length);
        const unsigned dice = r.below(100);
        if (dice < 34) {
            e.kind = SITE;
            e.mode = r.below(MODES);
            e.target = r.below(3) ? 15 : 1u << r.below(STREAMS);
            e.amount = r.below(2) ? 100 : 10 + int32_t(r.below(80));
        } else if (dice < 40) {
            e.kind = REFUSE;
            e.mode = r.below(3);
            e.amount = 1 + int32_t(r.below(r.below(3) ? 4 : 20));
            e.length = HOUR + r.below(12 * HOUR);
            e.target = !r.below(3); // the website never takes them
        } else if (dice < 48) {
            e.kind = seed % 4 == 3 ? NO_GATEWAY : WIFI;
            if (!r.below(4)) {
                e.length = 12 * HOUR + r.below(3 * DAY);
                if (r.below(2)) { // the website refuses a part of the backlog
                    Happening refuse;
                    refuse.at = e.at + e.length;
                    refuse.length = HOUR + r.below(18 * HOUR);
                    refuse.kind = REFUSE;
                    refuse.mode = r.below(3);
                    refuse.amount = 5 + int32_t(r.below(40));
                    out.push_back(refuse);
                }
            }
        } else if (dice < 54) {
            e.kind = RESTART;
            e.length = 0;
        } else if (dice < 68) {
            e.kind = CUT;
            e.length = 0;
            e.amount = 1 + int32_t(r.below(12));
        } else if (dice < 74) {
            e.kind = WRITES;
            e.mode = r.below(3);
            e.target = r.below(5);
        } else if (dice < 79) {
            e.kind = NO_FILE;
            e.amount = r.below(2) ? 100 : 10 + int32_t(r.below(80));
            e.target = r.below(5);
        } else if (dice < 82) {
            e.kind = FLASH_FAULT;
            e.amount = r.below(2) ? 100 : 10 + int32_t(r.below(80));
            e.target = 2 + r.below(3);
            e.length = std::min<uint64_t>(e.length, 10 * MINUTE);
        } else if (dice < 86) {
            e.kind = MEMORY;
        } else if (dice < 88) {
            e.kind = LOCK;
            e.length = std::min<uint64_t>(e.length, 5 * MINUTE);
        } else if (dice < 93) {
            e.kind = CLOCK;
            e.amount = r.pick(STEP) * (r.below(2) ? 1 : -1);
        } else if (dice < 96) {
            e.kind = NO_CLOCK;
        } else if (dice < 97) {
            e.kind = NO_GATEWAY;
        } else if (dice < 98) {
            e.kind = CARD;
            e.length = 0;
        } else e.kind = WATCH;
        out.push_back(e);
    }
    return out;
}
uint64_t endOf(const std::vector<Happening> &events, unsigned days) {
    uint64_t end = days * DAY;
    for (const Happening &e : events) end = std::max(end, e.at + e.length);
    return end;
}
void explain(bool gas, uint32_t seed, unsigned days, std::vector<Happening> events, Result result) {
    const uint64_t end = endOf(events, days);
    const size_t all = events.size();
    const bool final = result.at >= end + 14 * HOUR;
    // Take out blocks of events, then single ones, as long as the same check fails.
    const unsigned most = getenv("SOAK_PLAYS") ? unsigned(atoi(getenv("SOAK_PLAYS"))) : 400;
    unsigned plays = 0;
    for (size_t block = std::max<size_t>(1, events.size() / 2);;) {
        bool shorter = false;
        for (size_t at = 0; at < events.size() && plays < most; ++plays) {
            std::vector<Happening> less = events;
            less.erase(less.begin() + long(at), less.begin() + long(std::min(events.size(), at + block)));
            const Result again = play(gas, seed, less, end, final ? UINT64_MAX : result.at + 2 * HOUR);
            if (again.check == result.check) { events = less; result = again; shorter = true; }
            else at += block;
        }
        if (block > 1) block /= 2;
        else if (!shorter || plays >= most) break;
    }
    printf("FAIL seed %u %s%s, %u days: %s\n  %s\n  %u of %u events matter:\n", unsigned(seed), gas ? "gas" : "power", seed % 4 == 3 ? " with LoRa only" : seed % 2 ? "" : " with LoRa",
           days, result.check.c_str(), result.detail.c_str(), unsigned(events.size()), unsigned(all));
    for (const Happening &e : events) printf("    %s\n", describe(e).c_str());
    if (!getenv("SOAK_TRACE")) return;
    tracing = true;
    play(gas, seed, events, end);
    tracing = false;
}
// A station without Wi-Fi whose clock is ahead for some hours: the Gateway takes records
// from the future, then the clock is corrected. Every record must still arrive.
constexpr uint32_t LORA_ONLY = 3;
unsigned clockCorrectedOverLora() {
    unsigned failures = 0;
    for (bool gas : {true, false}) for (int32_t ahead : {400, 7200, 90000}) for (bool restart : {false, true}) {
        std::vector<Happening> events(restart ? 2 : 1);
        events[0].at = 3 * HOUR;
        events[0].length = 5 * HOUR;
        events[0].kind = CLOCK;
        events[0].amount = ahead;
        if (restart) { events[1].at = 8 * HOUR; events[1].kind = RESTART; }
        const uint64_t before = totals.fromFuture;
        Result result = play(gas, LORA_ONLY, events, DAY);
        if (result.check.empty() && totals.fromFuture == before && ahead >= 7200) result.check = "a record from the future goes over LoRa in this case";
        if (result.check.empty()) continue;
        ++failures;
        printf("FAIL clock ahead by %d s, %s with LoRa only%s: %s\n  %s\n", int(ahead), gas ? "gas" : "power", restart ? ", restart" : "",
               result.check.c_str(), result.detail.c_str());
    }
    return failures;
}

Happening event(Kind kind, uint64_t at, uint64_t length, uint32_t mode = 0, int32_t amount = 0, uint32_t target = 0) {
    Happening e;
    e.kind = kind;
    e.at = at;
    e.length = length;
    e.mode = mode;
    e.amount = amount;
    e.target = target;
    return e;
}
// A day file that cannot be renamed for longer than the queue holds: the last hour
// of the old day and a later hour reach the archive together, between two scans.
unsigned stagedHourOverLora() {
    const uint64_t before = totals.passedStaged;
    unsigned failures = 0;
    for (unsigned second : {12, 14, 16}) { // the scan of the old day falls directly before the save
        const Happening fault = event(WRITES, 20 * HOUR + 30 * MINUTE, 7 * HOUR + 40 * MINUTE + second * SECOND, 2, 0, 2);
        const Result result = play(true, LORA_ONLY, {fault}, 30 * HOUR, 29 * HOUR);
        if (result.check.empty()) continue;
        ++failures;
        printf("FAIL an hour that waited in the staged file, LoRa only: %s\n  %s\n    %s\n", result.check.c_str(), result.detail.c_str(), describe(fault).c_str());
    }
    if (!failures && totals.passedStaged == before) { ++failures; puts("FAIL the known limit of a staged hour over LoRa shows in this case"); }
    return failures;
}
// Cases that random events rarely build: a backlog of some days with refusals that fill
// the list, or with day files that cannot be opened for a while, and a clock that is
// ahead during a capture.
unsigned httpsCases() {
    enum : uint32_t { HTTP_400, HTTP_409, HTTPS_ONLY = 1 };
    const uint64_t back = 40 * HOUR; // the end of the outage
    const Happening away = event(WIFI, HOUR, back - HOUR);
    // Captured at 17:00 WIB of a clock that is ahead, and still waiting when it is corrected.
    const Happening ahead = event(CLOCK, 3 * HOUR, 4 * HOUR, 0, 7200);
    const Happening offline = event(WIFI, 5 * HOUR, 2 * HOUR + 10 * MINUTE);
    struct Case { const char *what; bool gas; std::vector<Happening> events; bool fillsList, givesUp; };
    const Case cases[] = {
        {"a full list without a 409 holds the stream", true,
         {away, event(REFUSE, back, 20 * HOUR, HTTP_400, 14), event(REFUSE, back + 5 * HOUR, 15 * HOUR, HTTP_400, 4)}, true, false},
        {"a 409 leaves a full list after an accepted record", true,
         {away, event(REFUSE, back, 20 * HOUR, HTTP_400, 14), event(REFUSE, back + 5 * HOUR, 15 * HOUR, HTTP_409, 4)}, true, true},
        {"a website that refuses everything empties no list", true,
         {away, event(REFUSE, back, 20 * HOUR, HTTP_400, 14), event(REFUSE, back, 20 * HOUR, HTTP_409, 60)}, true, false},
        {"records from the future", true, {ahead, offline}, false, false},
        {"records from the future", false, {ahead, offline}, false, false},
        {"day files that cannot be opened", true, {away, event(NO_FILE, back - 10 * MINUTE, HOUR, 0, 60, 2)}, false, false},
        {"day files that cannot be opened", false, {away, event(NO_FILE, back - 10 * MINUTE, HOUR, 0, 60, 4)}, false, false},
        {"a read fault of 59 s", true, {away, event(FLASH_FAULT, back, 59 * SECOND, 0, 100, 2)}, false, false},
        {"a read fault of 59 s", false, {away, event(FLASH_FAULT, back, 59 * SECOND, 0, 100, 4)}, false, false},
    };
    unsigned failures = 0;
    for (const Case &c : cases) {
        const uint64_t before = totals.givenUp;
        uint64_t end = 0;
        for (const Happening &e : c.events) end = std::max(end, e.at + e.length);
        Result result = play(c.gas, HTTPS_ONLY, c.events, end + HOUR);
        if (result.check.empty() && c.fillsList && !run.filled) result = {"the list becomes full in this case", "", now()};
        if (result.check.empty() && c.givesUp != (totals.givenUp > before)) result = {"only the case with a 409 gives a record up", "", now()};
        if (result.check.empty()) continue;
        ++failures;
        printf("FAIL %s, %s: %s\n  %s\n", c.what, c.gas ? "gas" : "power", result.check.c_str(), result.detail.c_str());
        for (const Happening &e : c.events) printf("    %s\n", describe(e).c_str());
    }
    return failures;
}
} // namespace

// --------------------------------------------------------- calls of the firmware
void testPublish(const void *item, unsigned size) {
    if (size == sizeof(Status)) published = *static_cast<const Status *>(item);
}
BaseType_t testReceive(void *item, unsigned size, uint32_t) {
    pass(1000);
    if (size != sizeof(Input)) return 0;
    static Input in;
    in = Input{};
    in.station = run.wifi;
    in.utc = core.utc;
    in.clock = core.utc != 0;
    in.flow.sourceReady = true;
    in.flow.active = run.gas;
    in.flow.clockSampleMs = core.sampleMs;
    in.flow.clockRevision = core.revision;
    if (run.gas) {
        in.flow.sample = core.sample;
        in.flow.receivedAtMs = core.receivedMs;
        in.flow.samplePresent = true;
        in.flow.capturedUTC = core.captured;
        in.flow.queuedUTC = core.utc;
        in.flow.archiveRevision = core.archiveRevision;
        in.flow.archiveReady = core.usable;
    } else {
        in.active = core.log.day;
        in.previous = core.pending;
        in.durable = core.nvsOK || core.fsOK;
        in.profile = profiles::FORT;
        in.live = core.energyUTC && core.utc;
        in.liveCapturedUTC = core.energyUTC;
        in.liveEnergy = 1000;
    }
    memcpy(item, &in, sizeof(in));
    return pdTRUE;
}
struct TestHttpClient { esp_http_client_config_t config; std::string json; Reply reply; } client;
esp_http_client_handle_t esp_http_client_init(const esp_http_client_config_t *config) {
    client.config = *config;
    client.reply = Reply{};
    return &client;
}
esp_err_t esp_http_client_set_header(esp_http_client_handle_t, const char *, const char *) { return ESP_OK; }
esp_err_t esp_http_client_set_post_field(esp_http_client_handle_t c, const char *data, int size) {
    c->json.assign(data, size_t(size));
    return ESP_OK;
}
esp_err_t esp_http_client_perform(esp_http_client_handle_t c) {
    ++totals.requests;
    const uint32_t luck = mix(run.seed, uint32_t(now()));
    pass(300 + luck % 1500); // a restart here: the website has nothing
    if (run.wifi) c->reply = websiteAnswer(c->json);
    else c->reply = noAnswer();
    pass(c->reply.transport == ESP_FAIL ? 6000 : 200 + luck / 1500 % 800); // a restart here: no receipt
    esp_http_client_event_t event{};
    event.user_data = c->config.user_data;
    if (c->reply.retryAfter) {
        std::string key = "Retry-After", value = std::to_string(c->reply.retryAfter);
        event.event_id = HTTP_EVENT_ON_HEADER;
        event.header_key = &key[0];
        event.header_value = &value[0];
        c->config.event_handler(&event);
    }
    if (!c->reply.body.empty()) {
        event.event_id = HTTP_EVENT_ON_DATA;
        event.data = &c->reply.body[0];
        event.data_len = int(c->reply.body.size());
        c->config.event_handler(&event);
    }
    return c->reply.transport;
}
int esp_http_client_get_status_code(esp_http_client_handle_t c) { return c->reply.http; }
int esp_http_client_get_errno(esp_http_client_handle_t) { return 113; }
esp_err_t esp_http_client_get_and_clear_last_tls_error(esp_http_client_handle_t, int *error, int *flags) {
    *error = *flags = 0;
    return ESP_OK;
}
esp_err_t esp_http_client_cleanup(esp_http_client_handle_t) { return ESP_OK; }
namespace fort { namespace heap {
bool enterTls(bool) { return !run.noMemory; }
void leaveTls() {}
bool rescueMode(bool) { return false; }
}}

int main(int count, char **values) {
    const uint32_t first = count > 2 ? uint32_t(atoi(values[1])) : 1, seeds = count > 2 ? uint32_t(atoi(values[2])) : count > 1 ? 0 : 4;
    const unsigned days = count > 3 ? unsigned(atoi(values[3])) : 3;
    unsigned failures = count > 2 ? 0 : clockCorrectedOverLora() + stagedHourOverLora() + httpsCases();
    std::map<std::string, unsigned> kinds;
    for (uint32_t seed = first; seed < first + seeds; ++seed) for (bool gas : {true, false}) {
        const std::vector<Happening> events = plan(seed, gas, days);
        const Result result = play(gas, seed, events, endOf(events, days));
        if (result.check.empty()) continue;
        ++failures;
        // Two shortened lists per check are enough to work with.
        if (kinds[result.check]++ < 2) explain(gas, seed, days, events, result);
        else printf("FAIL seed %u %s: %s\n  %s\n", unsigned(seed), gas ? "gas" : "power", result.check.c_str(), result.detail.c_str());
        fflush(stdout);
    }
    const auto line = [](const char *what, uint64_t number) { printf("  %-50s %lu\n", what, (unsigned long)number); };
    printf("%.0f simulated days\n", totals.days);
    line("requests", totals.requests);
    line("starts", totals.starts);
    line("changes of the path", totals.changes);
    line("stored records at the website", totals.records);
    line("stored records over LoRa", totals.overLora);
    line("records from the future over LoRa", totals.fromFuture);
    line("trends at the website", totals.trends);
    line("duplicates", totals.duplicates);
    line("sent again for a new registration", totals.repeated);
    line("another body under the same ID", totals.conflicts);
    line("refused trends", totals.refusedTrends);
    line("refused records, set aside", totals.setAside);
    line("refused records that left the full list", totals.givenUp);
    line("runs that end with a full list and a refusal", totals.held);
    line("records on days that the flash did not return", totals.skipped);
    line("known limit, staged hours that LoRa passed", totals.passedStaged);
    line("known limit, minutes without a trend, file full", totals.fullTrendFile);
    line("captures checked by the clock", totals.checkedCaptures);
    line("hours lost in RAM at a restart", totals.lostInRam);
    line("records from the future at the end, not judged", totals.future);
    line("trends that became too old", totals.expired);
    line("flash changes by the uploader, worst day", totals.uploadWrites);
    line("flash changes, worst day", totals.allWrites);
    line("flash changes, worst day without a storage fault", totals.quietWrites);
    line("failed flash changes, worst day", totals.failedWrites);
    if (failures) { printf("%u runs failed\n", failures); return 1; }
    puts("Uplink soak tests passed");
}
#endif
