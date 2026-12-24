// SPDX-License-Identifier: GPL-3.0-only
// Native tests for the five-minute gas trend store-and-forward ring and the
// LittleFS storage budget it has to fit in.
#include "gas_trend_store.h"
#include "archive_retention.h"
#include "checkpoint_log.h"
#include "energy.h"
#include "flow_hourly.h"
#include <algorithm>
#include <cstdlib>
#include <iostream>
#include <map>
#include <string>

#define assert(x) do { if(!(x)) { std::cerr << "FAIL line " << __LINE__ << ": " << #x << "\n"; std::exit(1); } } while(0)
using namespace fort;
using namespace fort::iot;

namespace {
// In-memory filesystem with injected power loss: the next append keeps only
// `appendKeep` bytes and reports failure, as a brownout mid-write would.
struct MemFS {
    std::map<std::string, std::string> files;
    long appendKeep = -1;
    unsigned appends = 0, creates = 0;
    unsigned wrongHeaders = 0; // the next opened files return one wrong header byte
    std::string wrongCopy;
    std::string broken; // reads of this file end after `brokenAfter` bytes
    size_t brokenAfter = 0;
    unsigned goodOpens = 0; // before the fault begins
    unsigned opens = 0;
    bool confirmed = false;
    unsigned cleared = 0;
    bool faultConfirmed(const char *p) { return confirmed && broken == p; }
    void faultCleared(const char *) { ++cleared; }
    struct Reader {
        const std::string *data = nullptr;
        size_t pos = 0, end = SIZE_MAX;
        explicit operator bool() const { return data != nullptr; }
        size_t size() const { return data->size(); }
        size_t read(uint8_t *out, size_t n) {
            const size_t k = std::min(n, std::min(end, data->size()) - std::min(pos, end));
            memcpy(out, data->data() + pos, k);
            pos += k;
            return k;
        }
        bool seek(size_t at) {
            if (at > data->size()) return false;
            pos = at;
            return true;
        }
    };
    bool exists(const char *p) { return files.count(p) != 0; }
    bool remove(const char *p) { return files.erase(p) == 1; }
    bool rename(const char *a, const char *b) {
        if (!exists(a) || exists(b)) return false;
        files[b] = files[a];
        files.erase(a);
        return true;
    }
    bool create(const char *p, const uint8_t *d, size_t n) {
        ++creates;
        files[p] = std::string(reinterpret_cast<const char *>(d), n);
        return true;
    }
    bool append(const char *p, const uint8_t *d, size_t n) {
        ++appends;
        if (appendKeep >= 0) {
            files[p].append(reinterpret_cast<const char *>(d), std::min(n, size_t(appendKeep)));
            appendKeep = -1;
            return false;
        }
        files[p].append(reinterpret_cast<const char *>(d), n);
        return true;
    }
    Reader open(const char *p) {
        ++opens;
        Reader r;
        auto it = files.find(p);
        if (it != files.end()) r.data = &it->second;
        if (broken == p && !goodOpens) r.end = brokenAfter;
        if (goodOpens) --goodOpens;
        if (r.data && wrongHeaders && r.data->size() > 6) {
            --wrongHeaders;
            wrongCopy = *r.data;
            wrongCopy[6] = char(wrongCopy[6] ^ 1);
            r.data = &wrongCopy;
        }
        return r;
    }
};

constexpr uint32_t DAY0 = 20425;                 // 2025-12-03
constexpr uint32_t BASE = DAY0 * 86400;
constexpr uint32_t PRINT = 0x5eed1234;

TrendPoint point(uint32_t slot, uint32_t offset = 7, double total = 1000) {
    TrendPoint p;
    p.slot = slot;
    p.captured = slot + offset;
    p.sample.total = total + slot % 100000;
    p.sample.standard = 12.5f;
    p.sample.actual = 11.75f;
    p.sample.pressure = 101.25f;
    p.sample.temperature = -3.5f;
    return p;
}

Binding gasBinding() {
    Binding b;
    strcpy(b.device, "flow-01");
    strcpy(b.meter, "meterflow-01");
    strcpy(b.profile, "gas-turbine");
    return b;
}

void testCodecAndWindow() {
    const uint32_t slot = BASE + 300;
    // Capture window boundaries: 0 s and 120 s accepted, 121 s rejected.
    assert(GAS_TREND_CAPTURE_WINDOW_SECONDS == 120);
    assert(trendCaptureInWindow(slot, slot) && trendCaptureInWindow(slot, slot + 120));
    assert(!trendCaptureInWindow(slot, slot + 121) && !trendCaptureInWindow(slot, slot - 1));
    assert(trendDue(slot, slot - 300, slot, 0));
    assert(trendDue(slot + 120, slot - 300, slot + 120, 0));
    assert(trendDue(slot + 123, slot - 300, slot + 120, 3499));
    assert(!trendDue(slot + 121, slot - 300, slot + 121, 0));
    assert(!trendDue(slot + 120, slot, slot + 120, 0)); // one point per slot
    const Binding binding = gasBinding();
    Event a, b;
    assert(gasTrend(slot, slot + 120, point(slot).sample, binding, a));
    assert(!gasTrend(slot, slot + 121, point(slot).sample, binding, a));
    assert(trendPointValid(point(slot, 0)) && trendPointValid(point(slot, 120)) && !trendPointValid(point(slot, 121)));

    // A stored record reproduces the first body byte for byte (same event ID).
    TrendPoint p = point(slot, 77);
    p.sample.actual = NAN; // optional metrics stay omitted after the round trip
    uint8_t bytes[TREND_RECORD_BYTES];
    encodeTrendRecord(TrendKind::Capture, p, bytes);
    TrendKind kind;
    TrendPoint back;
    assert(decodeTrendRecord(bytes, DAY0, kind, back) && kind == TrendKind::Capture);
    assert(gasTrend(p.slot, p.captured, p.sample, binding, a));
    assert(gasTrend(back.slot, back.captured, back.sample, binding, b));
    assert(a.size == b.size && !strcmp(a.json, b.json) && !strcmp(a.id, b.id));
    assert(!strcmp(a.id, "gast_20251203T0005Z") && !strstr(a.json, "actual_flow_m3h"));
    // CRC rejection: every single-byte change is refused.
    for (unsigned i = 0; i < TREND_RECORD_BYTES; ++i) {
        uint8_t damaged[TREND_RECORD_BYTES];
        memcpy(damaged, bytes, sizeof(bytes));
        damaged[i] ^= 0x10;
        assert(!decodeTrendRecord(damaged, DAY0, kind, back));
    }
    assert(!decodeTrendRecord(bytes, DAY0 + 1, kind, back)); // record from another day
    uint8_t header[TREND_HEADER_BYTES];
    uint32_t day = 0, fingerprint = 0;
    encodeTrendHeader(DAY0, PRINT, header);
    assert(decodeTrendHeader(header, day, fingerprint) && day == DAY0 && fingerprint == PRINT);
    header[5] ^= 1;
    assert(!decodeTrendHeader(header, day, fingerprint));
}

void testReplies() {
    // Retire only after an acknowledgement; a duplicate (200, same id) retires.
    assert(classifyTrendReply(201, true, nullptr) == TrendReply::Accepted);
    assert(classifyTrendReply(200, true, nullptr) == TrendReply::Accepted);
    assert(classifyTrendReply(200, false, nullptr) == TrendReply::Retry);
    assert(classifyTrendReply(409, false, "EVENT_CONFLICT") == TrendReply::Rejected);
    assert(classifyTrendReply(409, false, "TREND_EXPIRED") == TrendReply::Rejected);
    assert(classifyTrendReply(400, false, "INVALID_IOT_EVENT") == TrendReply::Rejected);
    assert(classifyTrendReply(413, false, "BODY_TOO_LARGE") == TrendReply::Rejected);
    assert(classifyTrendReply(409, false, "SOMETHING_ELSE") == TrendReply::Retry);
    assert(classifyTrendReply(400, false, "proxy") == TrendReply::Retry);
    for (int http : {0, 301, 401, 403, 404, 415, 429, 500, 502, 503})
        assert(classifyTrendReply(http, false, http == 401 ? "DEVICE_UNAUTHORIZED" :
                                  http == 403 ? "DEVICE_BINDING_MISMATCH" :
                                  http == 503 ? "IOT_GAS_TREND_NOT_READY" : nullptr) == TrendReply::Retry);
}

void testRetireAfterAck() {
    MemFS fs;
    TrendRing<MemFS> ring(fs, PRINT);
    assert(ring.recover() && ring.counters().queued == 0);
    const uint32_t s1 = BASE + 600, s2 = BASE + 900;
    assert(ring.capture(point(s1)) == TrendStore::Stored);
    assert(ring.capture(point(s1, 9, 5)) == TrendStore::Exists); // first capture wins
    assert(ring.capture(point(s2)) == TrendStore::Stored);
    assert(ring.counters().queued == 2 && ring.counters().oldest == s1);
    TrendPoint out;
    // The current slot is excluded; it is sent from RAM first.
    assert(ring.next(s2 + 30, s2, out) == TrendNext::Found && out.slot == s1);
    // No acknowledgement: the record stays queued, also after a reboot.
    assert(ring.next(s2 + 31, s2, out) == TrendNext::Found && out.slot == s1);
    {
        TrendRing<MemFS> rebooted(fs, PRINT);
        assert(rebooted.recover() && rebooted.counters().queued == 2 && rebooted.counters().oldest == s1);
    }
    TrendPoint stored;
    assert(ring.next(s2 + 32, s2 + 300, stored) == TrendNext::Found && stored.slot == s1);
    assert(!memcmp(&stored.sample.total, &out.sample.total, sizeof(double)));
    // Duplicate reply (HTTP 200, same event_id) retires exactly like 201.
    assert(classifyTrendReply(200, true, nullptr) == TrendReply::Accepted);
    assert(ring.retire(s1, true) == TrendStore::Stored);
    ring.answered(s1);
    assert(ring.retire(s1, true) == TrendStore::Exists);
    assert(ring.counters().queued == 1);
    assert(ring.next(s2 + 33, s2 + 300, out) == TrendNext::Found && out.slot == s2);
    assert(ring.retire(s2, false) == TrendStore::Stored); // a confirmed rejection also retires
    ring.answered(s2);
    assert(ring.next(s2 + 34, s2 + 300, out) == TrendNext::Empty);
    assert(ring.counters().queued == 0 && ring.counters().oldest == 0);
    TrendRing<MemFS> rebooted(fs, PRINT);
    assert(rebooted.recover() && rebooted.counters().queued == 0);
    assert(rebooted.next(s2 + 35, s2 + 300, out) == TrendNext::Empty);
    assert(ring.retire(BASE + 1200, true) == TrendStore::Refused); // never captured
}

void testWraparound() {
    MemFS fs;
    TrendRing<MemFS> ring(fs, PRINT);
    assert(ring.recover());
    for (uint32_t day = 0; day < TREND_RING_DAYS; ++day)
        for (uint32_t s = 0; s < TREND_SLOTS_PER_DAY; ++s)
            assert(ring.capture(point(BASE + day * 86400 + s * 300)) == TrendStore::Stored);
    assert(ring.counters().queued == TREND_RING_SLOTS && TREND_RING_SLOTS == 4032);
    assert(ring.counters().oldest == BASE && ring.counters().dropped == 0);
    assert(fs.files.size() == TREND_RING_DAYS);
    // Day 15 reuses the oldest file: its 288 unacknowledged records are dropped.
    const uint32_t next = BASE + TREND_RING_DAYS * 86400;
    assert(ring.capture(point(next)) == TrendStore::Stored);
    assert(ring.counters().dropped == TREND_SLOTS_PER_DAY);
    assert(ring.counters().queued == TREND_RING_SLOTS - TREND_SLOTS_PER_DAY + 1);
    assert(ring.counters().oldest == BASE + 86400);
    assert(fs.files.size() == TREND_RING_DAYS);
    // A clock rollback cannot overwrite the newer day in the same position.
    assert(ring.capture(point(BASE + 300)) == TrendStore::Refused);
    TrendPoint out;
    assert(ring.next(next + 30, next, out) == TrendNext::Found && out.slot == BASE + 86400);
    // A full day with every record retired stays within the file bound.
    for (uint32_t s = 0; s < TREND_SLOTS_PER_DAY; ++s) assert(ring.retire(BASE + 86400 + s * 300, true) == TrendStore::Stored);
    char path[16];
    trendPath(DAY0 + 1, path);
    assert(fs.files[path].size() == TREND_HEADER_BYTES + 2 * TREND_SLOTS_PER_DAY * TREND_RECORD_BYTES);
    assert(fs.files[path].size() <= TREND_FILE_BYTES_MAX);
    assert(ring.next(next + 31, next, out) == TrendNext::Found && out.slot == BASE + 2 * 86400);
    for (const auto &file : fs.files) assert(file.second.size() <= TREND_FILE_BYTES_MAX);
}

void testDamageAndPowerLoss() {
    MemFS fs;
    TrendRing<MemFS> ring(fs, PRINT);
    assert(ring.recover());
    const uint32_t s1 = BASE + 3000, s2 = BASE + 3300, s3 = BASE + 3600;
    assert(ring.capture(point(s1)) == TrendStore::Stored);
    // Power loss after 10 of 32 bytes: the capture is reported as failed.
    fs.appendKeep = 10;
    assert(ring.capture(point(s2)) == TrendStore::Failed);
    char path[16];
    trendPath(DAY0, path);
    assert(fs.files[path].size() == TREND_HEADER_BYTES + TREND_RECORD_BYTES + 10);
    {
        // After reboot the truncated record is ignored.
        TrendRing<MemFS> rebooted(fs, PRINT);
        assert(rebooted.recover() && rebooted.counters().queued == 1);
        // The retry pads the tail into one invalid record and appends on a boundary.
        assert(rebooted.capture(point(s2)) == TrendStore::Stored);
        assert(fs.files[path].size() == TREND_HEADER_BYTES + 3 * TREND_RECORD_BYTES);
        assert(rebooted.capture(point(s3)) == TrendStore::Stored);
        TrendRing<MemFS> again(fs, PRINT);
        assert(again.recover() && again.counters().queued == 3);
        TrendPoint out;
        assert(again.next(s3 + 300, s3 + 300, out) == TrendNext::Found && out.slot == s1);
        // Power loss while writing the retire record keeps the record queued.
        fs.appendKeep = 31;
        assert(again.retire(s1, true) == TrendStore::Failed);
        TrendRing<MemFS> third(fs, PRINT);
        assert(third.recover() && third.counters().queued == 3);
        assert(third.retire(s1, true) == TrendStore::Stored && third.counters().queued == 2);
    }
    // CRC damage in a stored capture: that record is ignored, the slot can be captured again.
    fs.files[path][TREND_HEADER_BYTES + TREND_RECORD_BYTES * 2 + 8] ^= 0x40; // s2 after the pad record
    TrendRing<MemFS> damaged(fs, PRINT);
    assert(damaged.recover() && damaged.counters().queued == 1);
    TrendDayView view;
    assert(damaged.scan(DAY0 % TREND_RING_DAYS, view) && !view.has((s2 % 86400) / 300));
    assert(damaged.capture(point(s2)) == TrendStore::Stored && damaged.counters().queued == 2);
    // A damaged header hides the file and is quarantined once.
    fs.files[path][2] ^= 1;
    TrendRing<MemFS> hidden(fs, PRINT);
    assert(hidden.recover() && hidden.counters().queued == 0);
    assert(hidden.capture(point(s3 + 300)) == TrendStore::Stored);
    assert(fs.exists(TREND_QUARANTINE) && hidden.counters().queued == 1);
    // A point that waits under an earlier registration goes to the current card.
    TrendRing<MemFS> rebound(fs, PRINT + 1);
    assert(rebound.recover() && rebound.counters().queued == 1);
    TrendPoint out;
    assert(rebound.next(s3 + 1200, s3 + 1200, out) == TrendNext::Found && out.slot == s3 + 300);
}

// C38: one wrong read of a good header sets no file aside.
void testWrongHeaderRead() {
    for (unsigned wrong : {0u, 1u, 2u}) {
        MemFS fs;
        TrendRing<MemFS> ring(fs, PRINT);
        assert(ring.recover());
        for (unsigned n = 0; n < 200; ++n) assert(ring.capture(point(BASE + n * GAS_TREND_SECONDS)) == TrendStore::Stored);
        fs.wrongHeaders = wrong;
        assert(ring.capture(point(BASE + 200 * GAS_TREND_SECONDS)) == TrendStore::Stored);
        assert(!fs.wrongHeaders);
        assert(fs.exists(TREND_QUARANTINE) == (wrong == 2)); // wrong twice in a row is damage
        assert(ring.recover());
        const uint32_t end = BASE + 300 * GAS_TREND_SECONDS;
        unsigned sent = 0;
        TrendPoint out;
        while (ring.next(end, end, out) == TrendNext::Found) {
            ++sent;
            assert(ring.retire(out.slot, true) == TrendStore::Stored);
            ring.answered(out.slot);
        }
        assert(sent == (wrong == 2 ? 1u : 201u));
    }
}

// C36: three days of points, the first ones answered under the old card. After a
// new registration every waiting point is sent once and no answered one again.
void testNewRegistration() {
    for (unsigned answered : {0u, 1u, 100u, 288u, 400u, 814u}) {
        MemFS fs;
        const unsigned total = 3 * TREND_SLOTS_PER_DAY - 50;
        const uint32_t first = DAY0 * 86400UL;
        TrendRing<MemFS> old(fs, PRINT);
        assert(old.recover());
        for (unsigned n = 0; n < total; ++n) {
            assert(old.capture(point(first + n * 300)) == TrendStore::Stored);
            if (n < answered) assert(old.retire(first + n * 300, n % 2 == 0) == TrendStore::Stored);
        }
        const auto before = fs.files;
        TrendRing<MemFS> now(fs, PRINT + 1);
        assert(now.recover() && now.counters().queued == total - answered && !now.counters().dropped);
        assert(fs.files == before);
        // The next capture joins the file of the current day.
        assert(now.capture(point(first + total * 300)) == TrendStore::Stored);
        assert(!fs.exists(TREND_QUARANTINE) && fs.files.size() == 3);
        TrendPoint out;
        const uint32_t end = first + (total + 3) * 300;
        for (unsigned n = answered; n <= total; ++n) {
            assert(now.next(end, end, out) == TrendNext::Found && out.slot == first + n * 300);
            if (n == answered + 5) { // a restart in between
                now = TrendRing<MemFS>(fs, PRINT + 1);
                assert(now.recover() && now.next(end, end, out) == TrendNext::Found && out.slot == first + n * 300);
            }
            assert(now.retire(out.slot, true) == TrendStore::Stored);
            now.answered(out.slot);
        }
        assert(now.next(end, end, out) == TrendNext::Empty && !now.counters().queued && !now.counters().dropped);
        TrendRing<MemFS> again(fs, PRINT + 1);
        assert(again.recover() && !again.counters().queued);
    }
}

void testFourteenDayCutoff() {
    MemFS fs;
    TrendRing<MemFS> ring(fs, PRINT);
    assert(ring.recover());
    const TrendPoint early = point(BASE + 60000, 5), late = point(BASE + 60300, 5);
    assert(ring.capture(early) == TrendStore::Stored && ring.capture(late) == TrendStore::Stored);
    TrendPoint out;
    const uint32_t limit = early.captured + TREND_MAX_AGE_SECONDS;
    assert(ring.next(limit - 1, trendSlot(limit - 1), out) == TrendNext::Found && out.slot == early.slot);
    TrendRing<MemFS> later(fs, PRINT);
    assert(later.recover());
    assert(later.next(limit, trendSlot(limit), out) == TrendNext::Found && out.slot == late.slot);
    assert(later.next(limit + 300, trendSlot(limit + 300), out) == TrendNext::Empty);
    assert(later.counters().dropped == 0 && later.counters().queued == 2 && later.counters().oldest == 0);
    // Once the day's last possible capture is older than 14 days, the day is removed.
    const uint32_t gone = BASE + 86400 - 300 + 120 + TREND_MAX_AGE_SECONDS;
    assert(later.next(gone - 1, trendSlot(gone - 1), out) == TrendNext::Empty && fs.files.size() == 1);
    assert(later.next(gone, trendSlot(gone), out) == TrendNext::Empty);
    assert(fs.files.empty() && later.counters().dropped == 2 && later.counters().queued == 0);
}

// Worst-case LittleFS occupancy from the firmware's own bounds. LittleFS uses
// 4,096-byte blocks; files up to 512 bytes (cache size) are stored inline in
// directory metadata, larger files take whole blocks. A metadata pair is two
// blocks and is split when its compacted contents exceed half a block, so a
// pair is assumed to hold as little as 1,024 bytes of entries.
void testStorageBudget() {
    constexpr size_t BLOCK = 4096, PARTITION = 0x1e0000, BLOCKS = PARTITION / BLOCK, INLINE_MAX = 512;
    // Per directory entry: name, struct and mtime tags (12 bytes), a name of
    // at most 22 characters, the 8-byte CTZ reference and a 4-byte mtime,
    // rounded up to 64 bytes for commit and CRC tags.
    constexpr size_t ENTRY = 64;
    struct Row { const char *name; size_t count, bytes; };
    // Legacy power CSV: 72-byte header plus SLOT_COUNT rows of at most
    // 10 + 21 + 3 x 20 + 3 + 16 + 2 characters.
    const size_t csv = 72 + SLOT_COUNT * (10 + 21 + 3 * 20 + 3 + 16 + 2);
    const Row rows[] = {
        {"power CSV /d<day>.csv (62 days with leftovers)", LEFTOVER_KEEP_DAYS, csv},
        {"power captures /c<day>.bin (62 days with leftovers)", LEFTOVER_KEEP_DAYS, CAPTURE_RECORD_SIZE},
        {"gas hourly /gh<n>.bin (62 days)", flow_meter::RETENTION_DAYS, flow_meter::HOURLY_DAY_BYTES},
        {"gas trend /gt<n>.bin (14 days, new)", TREND_RING_DAYS, TREND_FILE_BYTES_MAX},
        {"ACK cursors (HTTPS power/gas, Adaptive-LoRa)", 8, 20},
        {"Lists of refused records (HTTPS power/gas)", 4, 124},
        {"staging copies (pending.csv, capture/gas-hour .pending)", 3, flow_meter::HOURLY_DAY_BYTES},
        {"quarantine .bad1..9 per staging name (exceptional)", 18, flow_meter::HOURLY_DAY_BYTES},
        {"trend quarantine /gt.bad (exceptional, new)", 1, TREND_FILE_BYTES_MAX},
    };
    const size_t superblock = 2, cow = 4; // one data block copy + staging + a metadata pair split
    size_t trendBlocks = 0, usedWith = 0, usedWithout = 0;
    std::cout << "LittleFS budget (" << BLOCKS << " blocks of " << BLOCK << " bytes):" << std::endl;
    for (int withTrend = 0; withTrend < 2; ++withTrend) {
        size_t dataBlocks = 0, metadataBytes = 0;
        for (const Row &row : rows) {
            const bool trend = strstr(row.name, "trend") != nullptr;
            if (trend && !withTrend) continue;
            const size_t each = row.bytes <= INLINE_MAX ? 0 : (row.bytes + BLOCK - 1 - 32) / (BLOCK - 32);
            const size_t blocks = row.count * each;
            dataBlocks += blocks;
            metadataBytes += row.count * (ENTRY + (row.bytes <= INLINE_MAX ? row.bytes : 0));
            if (trend) trendBlocks += blocks;
            if (withTrend)
                std::cout << "  " << row.name << ": " << row.count << " x " << row.bytes << " B = "
                          << blocks << " blocks" << (each ? "" : " (inline)") << std::endl;
        }
        const size_t pairs = (metadataBytes + 1023) / 1024, metadata = 2 * pairs;
        const size_t used = superblock + dataBlocks + metadata + cow;
        (withTrend ? usedWith : usedWithout) = used;
        std::cout << "  " << (withTrend ? "with" : "without") << " trend ring: data " << dataBlocks
                  << " + metadata " << metadata << " (" << metadataBytes << " B, " << pairs << " pairs)"
                  << " + superblock " << superblock << " + copy-on-write " << cow << " = " << used
                  << " blocks (" << used * BLOCK << " B, " << (100 * used / BLOCKS) << "%)" << std::endl;
    }
    const size_t spare = BLOCKS - usedWith;
    std::cout << "  trend ring adds " << usedWith - usedWithout << " blocks ("
              << (usedWith - usedWithout) * BLOCK << " B); free " << spare << " blocks ("
              << spare * BLOCK << " B, " << (100 * spare / BLOCKS) << "%)" << std::endl;
    assert(trendBlocks == (TREND_RING_DAYS + 1) * 5);
    assert(spare * 4 >= BLOCKS); // at least 25% of the partition stays free
}
// A file that the flash does not return must not close the ring for the other days.
void testUnreadableFile() {
    for (size_t after : {size_t(0), size_t(TREND_HEADER_BYTES), size_t(TREND_HEADER_BYTES + TREND_RECORD_BYTES)}) {
        MemFS fs;
        TrendPoint out;
        {
            TrendRing<MemFS> ring(fs, PRINT);
            for (unsigned day = 0; day < 3; ++day) for (unsigned i = 0; i < 2; ++i)
                assert(ring.capture(point(BASE + day * 86400 + i * 300)) == TrendStore::Stored);
        }
        char path[16];
        trendPath(DAY0 + 1, path);
        fs.broken = path;
        fs.brokenAfter = after;
        const uint32_t now = BASE + 2 * 86400 + 1200;
        TrendRing<MemFS> ring(fs, PRINT);
        assert(!ring.recover()); // not confirmed yet: ask again, nothing changes
        assert(ring.capture(point(BASE + 86400 + 600)) == TrendStore::Failed && fs.files.size() == 3);
        fs.confirmed = true;
        assert(ring.recover() && ring.counters().queued == 4);
        for (uint32_t slot : {BASE, BASE + 300, BASE + 2 * 86400, BASE + 2 * 86400 + 300}) {
            assert(ring.next(now, now, out) == TrendNext::Found && out.slot == slot);
            assert(ring.retire(slot, true) == TrendStore::Stored);
        }
        assert(ring.next(now, now, out) == TrendNext::Empty && fs.files.size() == 3); // the file stays in place
        // The fault passes: its points are back after the next start.
        fs.confirmed = false;
        fs.broken.clear();
        TrendRing<MemFS> again(fs, PRINT);
        assert(again.recover() && again.counters().queued == 2);
        assert(again.next(now, now, out) == TrendNext::Found && out.slot == BASE + 86400);
    }
    { // The file is neither replaced nor moved, also when a new point belongs into it.
        MemFS fs;
        TrendRing<MemFS> ring(fs, PRINT);
        assert(ring.capture(point(BASE)) == TrendStore::Stored);
        const auto before = fs.files;
        char path[16];
        trendPath(DAY0, path);
        fs.broken = path;
        fs.confirmed = true;
        assert(ring.capture(point(BASE + 300)) == TrendStore::Failed && fs.files == before);
        // One wrong header, and the second read ends in the fault: still not damage.
        TrendRing<MemFS> other(fs, PRINT);
        fs.goodOpens = fs.wrongHeaders = 1;
        assert(other.capture(point(BASE + 300)) == TrendStore::Failed && fs.files == before);
        assert(ring.capture(point(BASE + 86400)) == TrendStore::Stored); // the next day has its own file
        assert(ring.retire(BASE + 86400, true) == TrendStore::Stored);
        ring.answered(BASE + 86400);
        assert(ring.counters().queued == 0);
        { // A retry for the file at fault reads no other file. Then the file is really
          // damaged: the earlier fault of its place must not keep it there.
            MemFS copy = fs;
            TrendRing<MemFS> again(copy, PRINT);
            assert(again.recover());
            const unsigned opened = copy.opens;
            assert(again.capture(point(BASE + 300)) == TrendStore::Failed && copy.opens - opened == 1);
            copy.broken.clear();
            copy.files[path][6] ^= 1;
            const std::string damaged = copy.files[path];
            assert(again.capture(point(BASE + 300)) == TrendStore::Stored);
            assert(copy.files[TREND_QUARANTINE] == damaged && copy.files[path] != damaged);
        }
        // The fault passes without a restart: the next capture finds the older point again.
        fs.broken.clear();
        assert(ring.capture(point(BASE + 86400 + 300)) == TrendStore::Stored && ring.counters().queued == 2);
        TrendPoint out;
        assert(ring.next(BASE + 90000, BASE + 90000, out) == TrendNext::Found && out.slot == BASE);
    }
}
} // namespace

int main() {
    testCodecAndWindow();
    testReplies();
    testRetireAfterAck();
    testWraparound();
    testDamageAndPowerLoss();
    testWrongHeaderRead();
    testUnreadableFile();
    testNewRegistration();
    testFourteenDayCutoff();
    testStorageBudget();
    std::cout << "PASS: gas trend ring wraparound, CRC rejection, power-loss tail, retire after ACK, duplicate retire, 14-day cut-off, 0/120/121 s window and LittleFS budget\n";
    return 0;
}
