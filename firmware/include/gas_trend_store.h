// SPDX-License-Identifier: GPL-3.0-only
#pragma once
// Five-minute gas trend store-and-forward ring.
//
// Pure C++11 over a small filesystem adapter, so native tests can inject
// power loss, CRC damage, wraparound and expiry. The firmware adapter in
// gas_trend_archive.cpp holds the LittleFS lock around every call.
//
// Layout: one append-only file per UTC day, /gt<day % 14>.bin, holding a
// 16-byte header and fixed 32-byte records. A capture record carries the
// exact slot, capture second and binary sample, so a resend encodes the same
// JSON body and event ID as the first attempt. A retire record (accepted or
// rejected) is appended only after the website answered. Nothing is ever
// rewritten in place: LittleFS appends copy at most the last 4 KiB block.
#include "iot_gas_contract.h"
#include <cmath>
#include <cstdint>
#include <cstdio>
#include <cstring>

namespace fort { namespace iot {

constexpr unsigned TREND_RING_DAYS = 14;
constexpr unsigned TREND_SLOTS_PER_DAY = 86400 / GAS_TREND_SECONDS;              // 288
constexpr unsigned TREND_RING_SLOTS = TREND_RING_DAYS * TREND_SLOTS_PER_DAY;      // 4,032
constexpr uint32_t TREND_MAX_AGE_SECONDS = TREND_RING_DAYS * 86400UL;             // website limit
constexpr size_t TREND_HEADER_BYTES = 16, TREND_RECORD_BYTES = 32;
// Captures plus one retire record per slot, plus padding left by power loss
// during an append. A full file refuses further appends instead of growing.
constexpr unsigned TREND_PAD_RECORDS_MAX = 24;
constexpr unsigned TREND_FILE_RECORDS_MAX = 2 * TREND_SLOTS_PER_DAY + TREND_PAD_RECORDS_MAX;
constexpr size_t TREND_FILE_BYTES_MAX = TREND_HEADER_BYTES + TREND_FILE_RECORDS_MAX * TREND_RECORD_BYTES;
constexpr size_t TREND_BITMAP_BYTES = (TREND_SLOTS_PER_DAY + 7) / 8;
constexpr unsigned TREND_SCAN_RECORDS = 8; // 256-byte stack chunk per read
static_assert(86400 % GAS_TREND_SECONDS == 0, "Trend slots must tile a UTC day");
static_assert(TREND_FILE_BYTES_MAX == 19216, "Storage budget in docs/REFERENCE.md#storage-budget assumes 19,216 bytes");

enum class TrendKind : uint8_t { Capture = 'C', Accepted = 'A', Rejected = 'R' };

struct TrendPoint {
    uint32_t slot = 0, captured = 0;
    flow_meter::Sample sample{};
};

inline bool trendPointValid(const TrendPoint &p) {
    return p.slot >= CLOCK_MIN_UTC && p.slot <= CLOCK_MAX_UTC && trendCaptureInWindow(p.slot, p.captured) &&
           std::isfinite(p.sample.total) && p.sample.total >= 0 &&
           std::isfinite(p.sample.standard) && p.sample.standard >= 0;
}

inline void trendPath(uint32_t day, char (&out)[16]) {
    snprintf(out, sizeof(out), "/gt%u.bin", unsigned(day % TREND_RING_DAYS));
}
constexpr char TREND_QUARANTINE[] = "/gt.bad";

// Record: 0 u8 kind, 1 u8 capture offset (s), 2 u32 slot, 6 f64 total,
// 14 f32 temperature, 18 f32 pressure, 22 f32 actual, 26 f32 standard,
// 30 u16 CRC over bytes 0..29. Retire records keep bytes 1 and 6..29 zero.
inline void encodeTrendRecord(TrendKind kind, const TrendPoint &p, uint8_t (&out)[TREND_RECORD_BYTES]) {
    using flow_meter::putNumber;
    memset(out, 0, sizeof(out));
    out[0] = uint8_t(kind);
    putNumber<uint32_t>(out + 2, p.slot);
    if (kind == TrendKind::Capture) {
        out[1] = uint8_t(p.captured - p.slot);
        putNumber<uint64_t>(out + 6, p.sample.total);
        putNumber<uint32_t>(out + 14, p.sample.temperature);
        putNumber<uint32_t>(out + 18, p.sample.pressure);
        putNumber<uint32_t>(out + 22, p.sample.actual);
        putNumber<uint32_t>(out + 26, p.sample.standard);
    }
    putNumber<uint16_t>(out + 30, crc16(out, TREND_RECORD_BYTES - 2));
}

inline bool decodeTrendRecord(const uint8_t *in, uint32_t day, TrendKind &kind, TrendPoint &out) {
    using flow_meter::getNumber;
    if (crc16(in, TREND_RECORD_BYTES - 2) != getNumber<uint16_t, uint16_t>(in + 30)) return false;
    TrendPoint p;
    p.slot = getNumber<uint32_t, uint32_t>(in + 2);
    if (p.slot / 86400 != day || p.slot % GAS_TREND_SECONDS) return false;
    const uint8_t type = in[0];
    if (type == uint8_t(TrendKind::Capture)) {
        p.captured = p.slot + in[1];
        p.sample.total = getNumber<uint64_t, double>(in + 6);
        p.sample.temperature = getNumber<uint32_t, float>(in + 14);
        p.sample.pressure = getNumber<uint32_t, float>(in + 18);
        p.sample.actual = getNumber<uint32_t, float>(in + 22);
        p.sample.standard = getNumber<uint32_t, float>(in + 26);
        if (!trendPointValid(p)) return false;
        kind = TrendKind::Capture;
    } else if (type == uint8_t(TrendKind::Accepted) || type == uint8_t(TrendKind::Rejected)) {
        if (in[1]) return false;
        for (unsigned i = 6; i < 30; ++i) if (in[i]) return false;
        kind = TrendKind(type);
    } else return false;
    out = p;
    return true;
}

// The fingerprint names the registration that started the file. Every point has
// its own mark for an answer, so a later registration sends the ones that still wait.
// Header: 0 "GTR1", 4 u32 UTC day, 8 u32 binding fingerprint, 12 u16 zero, 14 u16 CRC.
inline void encodeTrendHeader(uint32_t day, uint32_t fingerprint, uint8_t (&out)[TREND_HEADER_BYTES]) {
    using flow_meter::putNumber;
    memset(out, 0, sizeof(out));
    memcpy(out, "GTR1", 4);
    putNumber<uint32_t>(out + 4, day);
    putNumber<uint32_t>(out + 8, fingerprint);
    putNumber<uint16_t>(out + 14, crc16(out, TREND_HEADER_BYTES - 2));
}

inline bool decodeTrendHeader(const uint8_t *in, uint32_t &day, uint32_t &fingerprint) {
    using flow_meter::getNumber;
    if (memcmp(in, "GTR1", 4) || in[12] || in[13] ||
        crc16(in, TREND_HEADER_BYTES - 2) != getNumber<uint16_t, uint16_t>(in + 14)) return false;
    day = getNumber<uint32_t, uint32_t>(in + 4);
    fingerprint = getNumber<uint32_t, uint32_t>(in + 8);
    return day >= CLOCK_MIN_UTC / 86400 && day <= CLOCK_MAX_UTC / 86400;
}

// A website reply to one trend POST. Duplicate (HTTP 200 with the same
// event_id) retires the record like a first acceptance. Only documented
// per-record rejections retire it as rejected; every other answer, including
// authentication, rate limits, redirects and a missing trend table, keeps it.
enum class TrendReply : uint8_t { Accepted, Rejected, Retry };
inline TrendReply classifyTrendReply(int http, bool receiptMatches, const char *error) {
    if ((http == 200 || http == 201) && receiptMatches) return TrendReply::Accepted;
    if (!error) return TrendReply::Retry;
    if (http == 409 && (!strcmp(error, "EVENT_CONFLICT") || !strcmp(error, "TREND_EXPIRED")))
        return TrendReply::Rejected;
    if ((http == 400 || http == 413) && confirmedIngestRejection(http, error)) return TrendReply::Rejected;
    return TrendReply::Retry;
}

struct TrendCounters {
    uint32_t queued = 0;  // stored captures without a retire record
    uint32_t oldest = 0;  // slot of the oldest queued record still to be sent, 0 when none
    uint32_t dropped = 0; // unacknowledged records overwritten or aged out since boot
};

struct TrendDayView {
    enum State : uint8_t { Absent, Ready, Corrupt, Faulty } state = Absent;
    uint32_t day = 0;
    size_t size = 0, records = 0, tail = 0;
    uint8_t captured[TREND_BITMAP_BYTES]{}, retired[TREND_BITMAP_BYTES]{};
    bool pending(unsigned i) const {
        return (captured[i / 8] >> (i % 8) & 1) && !(retired[i / 8] >> (i % 8) & 1);
    }
    bool has(unsigned i) const { return captured[i / 8] >> (i % 8) & 1; }
    unsigned pendingCount() const {
        unsigned n = 0;
        for (unsigned i = 0; i < TREND_SLOTS_PER_DAY; ++i) n += pending(i);
        return n;
    }
};

enum class TrendStore : uint8_t { Stored, Exists, Refused, Failed };
enum class TrendNext : uint8_t { Found, Empty, Failed };

// FS must provide: exists(path), remove(path), rename(from,to),
// create(path,data,n) (truncate and write), append(path,data,n) and
// open(path) returning a reader with bool conversion, size(), read(buf,n)
// and seek(pos). Each call returns false or a short read on failure.
// faultConfirmed(path) is asked after such a failure: true when the flash has
// refused this file for some time (FaultLog). faultCleared(path) follows a good scan.
template<class FS>
class TrendRing {
public:
    TrendRing(FS &fs, uint32_t fingerprint) : fs_(&fs), fingerprint_(fingerprint) {}

    const TrendCounters &counters() const { return counters_; }

    // Count every stored, unacknowledged capture. Damaged records are ignored
    // and damaged headers make their file invisible until it is replaced.
    bool recover() {
        TrendCounters next;
        next.dropped = counters_.dropped;
        const uint16_t before = faulty_;
        faulty_ = 0;
        for (unsigned i = 0; i < TREND_RING_DAYS; ++i) {
            TrendDayView view;
            if (!scan(i, view)) { faulty_ |= before; return false; }
            if (view.state != TrendDayView::Ready) continue;
            for (unsigned s = 0; s < TREND_SLOTS_PER_DAY; ++s) {
                if (!view.pending(s)) continue;
                ++next.queued;
                const uint32_t slot = view.day * 86400 + s * GAS_TREND_SECONDS;
                if (!next.oldest || slot < next.oldest) next.oldest = slot;
            }
        }
        if (before & ~faulty_) searchFrom_ = 0; // a file is back, its points can be older
        counters_ = next;
        return true;
    }

    // Persist a captured point. An older day in the same ring position is the
    // oldest day: its unacknowledged records are counted as dropped.
    TrendStore capture(const TrendPoint &p) {
        if (!trendPointValid(p)) return TrendStore::Refused;
        const uint32_t day = p.slot / 86400;
        const unsigned index = day % TREND_RING_DAYS;
        char path[16];
        trendPath(day, path);
        TrendDayView view;
        if (!scan(index, view) || view.state == TrendDayView::Faulty) return TrendStore::Failed;
        if (faulty_) recover(); // looks whether a file can be read again; not before the own file is
        uint8_t record[TREND_RECORD_BYTES];
        encodeTrendRecord(TrendKind::Capture, p, record);
        if (view.state == TrendDayView::Ready && view.day > day) return TrendStore::Refused; // clock rollback
        if (p.slot < searchFrom_) searchFrom_ = p.slot;
        if (view.state == TrendDayView::Ready && view.day == day) {
            const unsigned s = (p.slot % 86400) / GAS_TREND_SECONDS;
            if (view.has(s)) return TrendStore::Exists; // the first verified capture wins
            if (view.records + 2 > TREND_FILE_RECORDS_MAX) return TrendStore::Refused;
            if (!appendRecord(path, view, record)) return TrendStore::Failed;
            ++counters_.queued;
            if (!counters_.oldest || p.slot < counters_.oldest) counters_.oldest = p.slot;
            return TrendStore::Stored;
        }
        const bool overwrite = view.state == TrendDayView::Ready;
        if (overwrite) {
            counters_.dropped += view.pendingCount();
            if (!fs_->remove(path)) return TrendStore::Failed;
        } else if (view.state != TrendDayView::Absent && !quarantine(path)) {
            return TrendStore::Failed;
        }
        uint8_t bytes[TREND_HEADER_BYTES + TREND_RECORD_BYTES];
        uint8_t header[TREND_HEADER_BYTES];
        encodeTrendHeader(day, fingerprint_, header);
        memcpy(bytes, header, sizeof(header));
        memcpy(bytes + sizeof(header), record, sizeof(record));
        const bool written = fs_->create(path, bytes, sizeof(bytes)) && verify(path, 0, bytes, sizeof(bytes));
        // Recount after removing a day, so queued and oldest match the flash.
        if (!recover() || !written) return TrendStore::Failed;
        return TrendStore::Stored;
    }

    // Append a retire record after the website answered. A record that is no
    // longer in the ring (overwritten) or already retired needs no write.
    TrendStore retire(uint32_t slot, bool accepted) {
        const uint32_t day = slot / 86400;
        char path[16];
        trendPath(day, path);
        TrendDayView view;
        if (!scan(day % TREND_RING_DAYS, view)) return TrendStore::Failed;
        const unsigned s = (slot % 86400) / GAS_TREND_SECONDS;
        if (view.state != TrendDayView::Ready || view.day != day || !view.has(s)) return TrendStore::Refused;
        if (!view.pending(s)) return TrendStore::Exists;
        TrendPoint p;
        p.slot = slot;
        uint8_t record[TREND_RECORD_BYTES];
        encodeTrendRecord(accepted ? TrendKind::Accepted : TrendKind::Rejected, p, record);
        if (!appendRecord(path, view, record)) return TrendStore::Failed;
        if (counters_.queued) --counters_.queued;
        if (counters_.oldest == slot) counters_.oldest = 0; // refreshed by the next search
        return TrendStore::Stored;
    }

    // The oldest unacknowledged capture before `before` that the website can
    // still accept. Expired records are never sent; a day whose last possible
    // capture is older than the limit is removed and counted as dropped.
    TrendNext next(uint32_t now, uint32_t before, TrendPoint &out) {
        uint32_t days[TREND_RING_DAYS]{}, oldest = 0;
        unsigned order[TREND_RING_DAYS]{}, count = 0;
        for (unsigned i = 0; i < TREND_RING_DAYS; ++i) {
            uint32_t day = 0;
            const int header = readHeader(i, day);
            if (header < 0) return TrendNext::Failed;
            if (header != 1) continue;
            unsigned at = count++;
            while (at && days[at - 1] > day) { days[at] = days[at - 1]; order[at] = order[at - 1]; --at; }
            days[at] = day;
            order[at] = i;
        }
        for (unsigned k = 0; k < count; ++k) {
            const uint32_t day = days[k];
            const uint32_t first = day * 86400;
            const uint32_t lastCapture = first + 86400 - GAS_TREND_SECONDS + GAS_TREND_CAPTURE_WINDOW_SECONDS;
            const bool expired = now >= lastCapture && now - lastCapture >= TREND_MAX_AGE_SECONDS;
            if (!expired && first + 86400 <= searchFrom_) continue;
            TrendDayView view;
            if (!scan(order[k], view)) return TrendNext::Failed;
            if (view.state != TrendDayView::Ready) continue;
            if (expired) {
                char path[16];
                trendPath(day, path);
                if (!fs_->remove(path)) return TrendNext::Failed;
                counters_.dropped += view.pendingCount();
                if (!recover()) return TrendNext::Failed;
                continue;
            }
            for (unsigned s = 0; s < TREND_SLOTS_PER_DAY; ++s) {
                const uint32_t slot = first + s * GAS_TREND_SECONDS;
                if (slot < searchFrom_ || !view.pending(s)) continue;
                if (slot >= before) { // the current slot is sent from RAM first
                    if (!oldest) oldest = slot;
                    break;
                }
                TrendPoint point;
                if (!find(order[k], slot, point)) return TrendNext::Failed;
                if (now < point.captured) continue; // not possible before `before`; keep it
                if (now - point.captured >= TREND_MAX_AGE_SECONDS) {
                    searchFrom_ = slot + GAS_TREND_SECONDS; // never resend; dropped when its day goes
                    continue;
                }
                counters_.oldest = slot;
                out = point;
                return TrendNext::Found;
            }
        }
        counters_.oldest = counters_.queued ? oldest : 0;
        return TrendNext::Empty;
    }

    // Move the search past a slot the website has answered, even if its retire
    // record could not be written (a later boot resends it as a duplicate).
    void answered(uint32_t slot) {
        if (slot + GAS_TREND_SECONDS > searchFrom_) searchFrom_ = slot + GAS_TREND_SECONDS;
    }

    // Read one day file. False: the filesystem failed, try again. Faulty: the flash
    // has not returned this file for some time. The other days go on. The file stays
    // in place, because the fault can pass and its points can still be waiting.
    bool scan(unsigned index, TrendDayView &view) {
        view = TrendDayView{};
        char path[16];
        trendPath(index, path);
        if (!fs_->exists(path)) return true;
        auto file = fs_->open(path);
        if (!file) return faulty(index, view);
        view.size = file.size();
        uint8_t header[TREND_HEADER_BYTES];
        uint32_t day = 0, fingerprint = 0;
        if (view.size < TREND_HEADER_BYTES) { view.state = TrendDayView::Corrupt; return true; }
        if (file.read(header, sizeof(header)) != sizeof(header)) return faulty(index, view);
        if (!decodeTrendHeader(header, day, fingerprint) || day % TREND_RING_DAYS != index) {
            // One read can return wrong bytes. Only a second wrong header is damage.
            const int again = readHeader(index, day);
            if (again < 0) return false;
            if (again == 2) { view = TrendDayView{}; view.state = TrendDayView::Faulty; return true; }
            if (!again) { view.state = TrendDayView::Corrupt; return true; }
        }
        view.day = day;
        view.records = (view.size - TREND_HEADER_BYTES) / TREND_RECORD_BYTES;
        view.tail = (view.size - TREND_HEADER_BYTES) % TREND_RECORD_BYTES;
        uint8_t chunk[TREND_SCAN_RECORDS * TREND_RECORD_BYTES];
        for (size_t done = 0; done < view.records && done < TREND_FILE_RECORDS_MAX;) {
            size_t n = view.records - done;
            if (n > TREND_SCAN_RECORDS) n = TREND_SCAN_RECORDS;
            if (file.read(chunk, n * TREND_RECORD_BYTES) != n * TREND_RECORD_BYTES) return faulty(index, view);
            for (size_t r = 0; r < n; ++r) {
                TrendKind kind;
                TrendPoint p;
                if (!decodeTrendRecord(chunk + r * TREND_RECORD_BYTES, day, kind, p)) continue; // CRC or range
                const unsigned s = (p.slot % 86400) / GAS_TREND_SECONDS;
                uint8_t *bits = kind == TrendKind::Capture ? view.captured : view.retired;
                bits[s / 8] |= uint8_t(1u << (s % 8));
            }
            done += n;
        }
        view.state = TrendDayView::Ready;
        fs_->faultCleared(path);
        return true;
    }

private:
    FS *fs_;
    uint32_t fingerprint_;
    TrendCounters counters_{};
    uint32_t searchFrom_ = 0;
    uint16_t faulty_ = 0; // files that the flash does not return, one bit each
    static_assert(TREND_RING_DAYS <= 16, "one bit per file");

    bool fault(unsigned index) {
        char path[16];
        trendPath(index, path);
        if (!fs_->faultConfirmed(path)) return false;
        faulty_ |= uint16_t(1u << index);
        return true;
    }
    bool faulty(unsigned index, TrendDayView &view) {
        if (!fault(index)) return false;
        view = TrendDayView{};
        view.state = TrendDayView::Faulty;
        return true;
    }
    // 1 when the header is valid, 0 when absent or unusable, 2 when the flash does
    // not return the file (confirmed), -1 on another I/O failure.
    int readHeader(unsigned index, uint32_t &day) {
        char path[16];
        trendPath(index, path);
        if (!fs_->exists(path)) return 0;
        auto file = fs_->open(path);
        if (!file) return fault(index) ? 2 : -1;
        if (file.size() < TREND_HEADER_BYTES) return 0;
        uint8_t header[TREND_HEADER_BYTES];
        uint32_t fingerprint = 0;
        if (file.read(header, sizeof(header)) != sizeof(header)) return fault(index) ? 2 : -1;
        return decodeTrendHeader(header, day, fingerprint) &&
               day % TREND_RING_DAYS == index ? 1 : 0;
    }

    bool find(unsigned index, uint32_t slot, TrendPoint &out) {
        char path[16];
        trendPath(index, path);
        auto file = fs_->open(path);
        if (!file || !file.seek(TREND_HEADER_BYTES)) return false;
        const size_t records = (file.size() - TREND_HEADER_BYTES) / TREND_RECORD_BYTES;
        uint8_t chunk[TREND_SCAN_RECORDS * TREND_RECORD_BYTES];
        for (size_t done = 0; done < records;) {
            size_t n = records - done;
            if (n > TREND_SCAN_RECORDS) n = TREND_SCAN_RECORDS;
            if (file.read(chunk, n * TREND_RECORD_BYTES) != n * TREND_RECORD_BYTES) return false;
            for (size_t r = 0; r < n; ++r) {
                TrendKind kind;
                TrendPoint p;
                if (decodeTrendRecord(chunk + r * TREND_RECORD_BYTES, slot / 86400, kind, p) &&
                    kind == TrendKind::Capture && p.slot == slot) {
                    out = p;
                    return true;
                }
            }
            done += n;
        }
        return false;
    }

    // A tail left by power loss is padded into one invalid record (rejected
    // by its CRC), so the new record starts on a record boundary.
    bool appendRecord(const char *path, const TrendDayView &view, const uint8_t (&record)[TREND_RECORD_BYTES]) {
        const size_t pad = view.tail ? TREND_RECORD_BYTES - view.tail : 0;
        if (view.records + (pad ? 2 : 1) > TREND_FILE_RECORDS_MAX) return false;
        uint8_t bytes[2 * TREND_RECORD_BYTES]{};
        memcpy(bytes + pad, record, sizeof(record));
        return fs_->append(path, bytes, pad + sizeof(record)) &&
               verify(path, view.size + pad, record, sizeof(record));
    }

    bool verify(const char *path, size_t offset, const uint8_t *expected, size_t size) {
        auto file = fs_->open(path);
        if (!file || file.size() != offset + size || !file.seek(offset)) return false;
        uint8_t buffer[TREND_HEADER_BYTES + TREND_RECORD_BYTES];
        if (size > sizeof(buffer)) return false;
        return file.read(buffer, size) == size && !memcmp(buffer, expected, size);
    }

    // Keep one damaged file for inspection; further damage replaces nothing
    // already quarantined and is removed so the ring keeps working.
    bool quarantine(const char *path) {
        if (!fs_->exists(TREND_QUARANTINE) && fs_->rename(path, TREND_QUARANTINE)) return true;
        return fs_->remove(path);
    }
};

}} // namespace fort::iot
