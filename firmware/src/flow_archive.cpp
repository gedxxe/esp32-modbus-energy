// SPDX-License-Identifier: GPL-3.0-only
#include "flow_archive.h"
#include "station_files.h"

namespace fort { namespace flow_meter {
namespace {

constexpr uint32_t LOCK_TIMEOUT_MS = 100;

class Lock {
    SemaphoreHandle_t owned;
public:
    explicit Lock(SemaphoreHandle_t lock):
        owned(lock && xSemaphoreTake(lock, pdMS_TO_TICKS(LOCK_TIMEOUT_MS)) == pdTRUE ? lock : nullptr) {}
    ~Lock() { if (owned) xSemaphoreGive(owned); }
    explicit operator bool() const { return owned != nullptr; }
};

StationFiles station;
HourlyFiles<StationFiles> files(station);

void reportMoved(uint32_t before) {
    if (files.moved() != before)
        Serial.printf("[Gas history] damaged day file kept under a .bad name, total=%lu\n", (unsigned long)files.moved());
}

} // namespace

HourlyRead readHourlyDay(SemaphoreHandle_t lock, uint32_t day, HourlyDay &out) {
    Lock guard(lock);
    return guard ? files.day(day, out) : HourlyRead::Busy;
}

bool recoverHourlyArchive(SemaphoreHandle_t lock, uint32_t *latestHour) {
    Lock guard(lock);
    if (!guard) return false;
    const uint32_t moved = files.moved();
    const bool promoted = files.promote();
    reportMoved(moved);
    if (!promoted) return false;
    if (!latestHour) return true;
    uint32_t newest = 0;
    HourlyDay day;
    for (unsigned i = 0; i < RETENTION_DAYS; ++i) {
        // A file that cannot be read now may hide the newest hour. That only
        // costs a repeated capture: a stored hour is never replaced.
        if (files.place(i, day) != HourlyRead::Ready) continue;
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
    Lock guard(lock);
    if (!guard) return HourlySave::Failed;
    const uint32_t moved = files.moved();
    const HourlySave result = files.save(hour, record);
    reportMoved(moved);
    return result;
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
