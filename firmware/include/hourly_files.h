// SPDX-License-Identifier: GPL-3.0-only
#pragma once
#include "archive_file.h"
#include "capture_archive.h"
#include "flow_hourly.h"
#include "pending_hours.h"

namespace fort { namespace flow_meter {

// Busy: not readable now, ask again. Corrupt: read completely and not usable.
enum class HourlyRead : uint8_t { Absent, Ready, Busy, Corrupt };

// Hourly day files in a ring of RETENTION_DAYS places, each with a backup and
// one shared staging file. The caller owns the filesystem lock. FS is described
// in archive_file.h and also provides exists, write, rename and remove.
template<class FS>
class HourlyFiles {
public:
    explicit HourlyFiles(FS &fs) : fs_(fs) {}

    static FilePath stage() { return FilePath("/gas-hour.pending"); }
    static FilePath dayPath(uint32_t day) {
        FilePath path;
        snprintf(path.text, sizeof(path.text), "/gh%u.bin", unsigned(day % RETENTION_DAYS));
        return path;
    }

    // The newest valid day stored in the ring place of `day`.
    HourlyRead place(uint32_t day, HourlyDay &out) {
        const FilePath path = dayPath(day);
        bool damaged = false;
        out.number = 0;
        for (const FilePath &name : {path, path + ".bak"}) {
            HourlyDay candidate;
            const FileRead result = readDay(name, day, candidate);
            if (result == FileRead::Unreadable) return HourlyRead::Busy;
            if (result == FileRead::Invalid) damaged = true;
            if (result != FileRead::Valid) continue;
            if (candidate.number > out.number ||
                (candidate.number == out.number && hourlyExtends(candidate, out))) {
                out = candidate;
            } else if (candidate.number == out.number && !hourlyExtends(out, candidate)) {
                return HourlyRead::Corrupt;
            }
        }
        if (damaged && out.number < day) return HourlyRead::Corrupt;
        if (out.number) return HourlyRead::Ready;
        return damaged ? HourlyRead::Corrupt : HourlyRead::Absent;
    }

    HourlyRead day(uint32_t number, HourlyDay &out) {
        const HourlyRead result = place(number, out);
        return result == HourlyRead::Ready && out.number != number ? HourlyRead::Absent : result;
    }

    // Finish an interrupted save. False: try again later.
    bool promote() {
        HourlyDay staged;
        switch (readDay(stage(), ANY_PLACE, staged)) {
            case FileRead::Absent: return true;
            case FileRead::Unreadable: return false;
            case FileRead::Invalid: return preserveCorruptCaptureStaging(fs_, stage());
            default: break;
        }
        HourlyDay existing;
        const HourlyRead result = place(staged.number, existing);
        if (result == HourlyRead::Busy) return false;
        if (result == HourlyRead::Corrupt && existing.number) return false;
        if (result == HourlyRead::Ready) {
            if (existing.number > staged.number) return false;
            if (hourlyExtends(existing, staged)) return fs_.remove(stage());
            if (existing.number == staged.number && !hourlyExtends(staged, existing)) return false;
        }
        const FilePath path = dayPath(staged.number);
        return installVerifiedArchive(fs_, stage(), path, path + ".bak", [&](const FilePath &name) {
            HourlyDay value;
            return readDay(name, staged.number, value);
        });
    }

    HourlySave save(uint32_t hour, const HourlyRecord &record) {
        if (!admitted(hour, record.started, record.captured)) return HourlySave::Refused;
        if (!promote()) return HourlySave::Failed;
        const uint32_t number = hour / (HOUR_SECONDS * HOURS_PER_DAY);
        const unsigned slot = (hour / HOUR_SECONDS) % HOURS_PER_DAY;
        HourlyDay day;
        const HourlyRead result = place(number, day);
        if (result == HourlyRead::Busy) return HourlySave::Failed;
        if (result == HourlyRead::Corrupt) return HourlySave::Unreadable;
        if (day.number > number) return HourlySave::Refused;
        if (day.number != number) {
            day = HourlyDay{};
            day.number = number;
        }
        if (day.records[slot].captured) return HourlySave::Saved; // An earlier verified capture wins.
        for (unsigned i = slot + 1; i < HOURS_PER_DAY; ++i)
            if (day.records[i].captured) return HourlySave::Refused; // A clock rollback must leave old gaps alone.
        day.records[slot] = record;
        return writeStage(day) && promote() ? HourlySave::Saved : HourlySave::Failed;
    }

private:
    static constexpr uint32_t ANY_PLACE = UINT32_MAX;
    FS &fs_;

    // A valid file of another ring place is damage as well.
    FileRead readDay(const FilePath &name, uint32_t day, HourlyDay &out) {
        uint8_t bytes[HOURLY_DAY_BYTES];
        return readArchiveFile(fs_, name, bytes, [](size_t size) { return size == HOURLY_DAY_BYTES; },
                               [&](const uint8_t *, size_t) {
            return decodeHourlyDay(bytes, out) &&
                   (day == ANY_PLACE || out.number % RETENTION_DAYS == day % RETENTION_DAYS);
        });
    }
    // Kept out of save(), so its buffers are gone before the promotion starts.
    __attribute__((noinline)) bool writeStage(const HourlyDay &day) {
        uint8_t bytes[HOURLY_DAY_BYTES], verify[HOURLY_DAY_BYTES];
        encodeHourlyDay(day, bytes);
        return fs_.write(stage(), bytes, sizeof(bytes)) && fs_.read(stage(), verify, sizeof(verify)) &&
               !memcmp(bytes, verify, sizeof(bytes));
    }
};

}} // namespace fort::flow_meter
