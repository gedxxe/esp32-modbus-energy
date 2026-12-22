// SPDX-License-Identifier: GPL-3.0-only
#include "flow_archive.h"
#include "capture_archive.h"
#include <LittleFS.h>

namespace fort { namespace flow_meter {
namespace {

const String stage("/gas-hour.pending");
constexpr uint32_t LOCK_TIMEOUT_MS = 100;

class Lock {
    SemaphoreHandle_t owned;
public:
    explicit Lock(SemaphoreHandle_t lock):
        owned(lock && xSemaphoreTake(lock, pdMS_TO_TICKS(LOCK_TIMEOUT_MS)) == pdTRUE ? lock : nullptr) {}
    ~Lock() { if (owned) xSemaphoreGive(owned); }
    explicit operator bool() const { return owned != nullptr; }
};

String dayPath(uint32_t day) { return "/gh" + String(day % RETENTION_DAYS) + ".bin"; }

bool read(const String &path, HourlyDay &out) {
    File f = LittleFS.open(path, "r");
    uint8_t bytes[HOURLY_DAY_BYTES];
    return f && f.size() == sizeof(bytes) && f.read(bytes, sizeof(bytes)) == sizeof(bytes) &&
           decodeHourlyDay(bytes, out);
}

HourlyRead readSlot(uint32_t day, HourlyDay &out) {
    const String path = dayPath(day), backup = path + ".bak";
    bool damaged = false;
    out.number = 0;
    for (const auto &name : {path, backup}) {
        if (!LittleFS.exists(name)) continue;
        HourlyDay candidate;
        if (!read(name, candidate) || dayPath(candidate.number) != path) {
            damaged = true;
            continue;
        }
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

bool promoteStage() {
    HourlyDay staged;
    if (!LittleFS.exists(stage)) return true;
    if (!read(stage, staged)) return preserveCorruptCaptureStaging(LittleFS, stage);
    const String path = dayPath(staged.number), backup = path + ".bak";
    HourlyDay existing;
    const auto result = readSlot(staged.number, existing);
    if (result == HourlyRead::Corrupt && existing.number) return false;
    if (result == HourlyRead::Ready) {
        if (existing.number > staged.number) return false;
        if (hourlyExtends(existing, staged)) return LittleFS.remove(stage);
        if (existing.number == staged.number && !hourlyExtends(staged, existing)) return false;
    }
    return installVerifiedArchive(LittleFS, stage, path, backup, [&](const String &name) {
        HourlyDay day;
        return read(name, day) && dayPath(day.number) == path;
    });
}

} // namespace

HourlyRead readHourlyDay(SemaphoreHandle_t lock, uint32_t day, HourlyDay &out) {
    Lock guard(lock);
    if (!guard) return HourlyRead::Busy;
    const auto result = readSlot(day, out);
    if (result == HourlyRead::Ready && out.number != day) return HourlyRead::Absent;
    return result;
}

bool recoverHourlyArchive(SemaphoreHandle_t lock, uint32_t *latestHour) {
    Lock guard(lock);
    if (!guard || !promoteStage()) return false;
    if (!latestHour) return true;
    uint32_t newest = 0;
    HourlyDay day;
    for (unsigned i = 0; i < RETENTION_DAYS; ++i) {
        if (readSlot(i, day) != HourlyRead::Ready) continue;
        for (unsigned slot = HOURS_PER_DAY; slot > 0; --slot) {
            if (!day.records[slot - 1].captured) continue;
            const uint32_t hour = hourAt(day.number, slot - 1);
            if (hour > newest) newest = hour;
            break;
        }
    }
    *latestHour = newest;
    return true;
}

HourlySave saveHourlyRecord(SemaphoreHandle_t lock, uint32_t hour, const HourlyRecord &record) {
    if (!admitted(hour, record.started, record.captured)) return HourlySave::Refused;
    Lock guard(lock);
    if (!guard || !promoteStage()) return HourlySave::Failed;
    const uint32_t number = hour / (HOUR_SECONDS * HOURS_PER_DAY);
    const unsigned slot = (hour / HOUR_SECONDS) % HOURS_PER_DAY;
    HourlyDay day;
    const auto result = readSlot(number, day);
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
    uint8_t bytes[HOURLY_DAY_BYTES], verify[HOURLY_DAY_BYTES];
    encodeHourlyDay(day, bytes);
    File f = LittleFS.open(stage, "w");
    if (!f) return HourlySave::Failed;
    const bool written = f.write(bytes, sizeof(bytes)) == sizeof(bytes);
    f.close();
    if (!written) return HourlySave::Failed;
    f = LittleFS.open(stage, "r");
    const bool verified = f && f.size() == sizeof(bytes) &&
                          f.read(verify, sizeof(verify)) == sizeof(verify) &&
                          !memcmp(bytes, verify, sizeof(bytes));
    f.close();
    return verified && promoteStage() ? HourlySave::Saved : HourlySave::Failed;
}

bool loadHourlyHistory(SemaphoreHandle_t lock, uint32_t end, double modulus, HourlyHistory &out) {
    if (end < CLOCK_MIN_UTC || end > CLOCK_MAX_UTC) return false;
    HourlyHistory next;
    next.end = end;
    HourlyDay day;
    HourlyRecord previous;
    uint32_t cachedDay = 0;
    bool found = false, intact = true;
    for (unsigned i = 0; i <= HISTORY_HOURS; ++i) {
        const uint32_t hour = end - (HISTORY_HOURS - i) * HOUR_SECONDS;
        const unsigned dayNumber = hour / (HOUR_SECONDS * HOURS_PER_DAY);
        if (cachedDay != dayNumber) {
            cachedDay = dayNumber;
            const auto result = readHourlyDay(lock, dayNumber, day);
            if (result == HourlyRead::Busy) return false;
            if (result == HourlyRead::Corrupt) intact = false;
            found = result == HourlyRead::Ready;
        }
        const HourlyRecord current = found ? day.records[(hour / HOUR_SECONDS) % HOURS_PER_DAY]
                                           : HourlyRecord{};
        if (i && consumption(hour - HOUR_SECONDS, previous, hour, current, modulus,
                             next.consumption[i - 1])) next.present |= uint64_t(1) << (i - 1);
        previous = current;
    }
    out = next;
    return intact;
}

}} // namespace fort::flow_meter
