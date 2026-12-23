// SPDX-License-Identifier: GPL-3.0-only
// Stored records that the website refused. The upload position passes such a
// record, so that the records behind it go out, and this list remembers it. The
// record itself stays in the archive and is offered again from there.
//
// Two files are written in turn, each kind of record has its own pair. The list
// is written before the position: a power cut in between repeats a record and
// never loses one. A new registration keeps the list, as it keeps the position,
// because no card has accepted these records yet.
#pragma once
#include "uplink_cursor.h"

namespace fort { namespace iot {

constexpr uint8_t REFUSED_LIMIT = 16;
constexpr size_t REFUSED_SIZE = 10 + REFUSED_LIMIT * 7 + 2;
// Wait after another refusal, and after an offer without an answer about the record.
constexpr uint32_t REFUSED_OFFER_MS = 4UL * 3600000UL, REFUSED_POSTPONE_MS = 15UL * 60000UL;

// What to do with a record that was refused now. Hold: the stream waits, so that
// a website that refuses everything cannot push the whole archive aside.
enum class RefusedStep : uint8_t { Hold, Listed, Add, Replace };

struct RefusedRecords {
    struct Item {
        uint64_t due = 0; // next offer, in RAM only: at once after a start
        uint32_t day = 0;
        uint16_t http = 0; // answer of the website
        uint8_t index = 0;
    };
    Item items[REFUSED_LIMIT];
    uint32_t sequence = 0;
    uint8_t count = 0, bank = 1;
    bool dirty = false;    // differs from the files
    bool accepted = false; // a normal record was accepted since an entry made room

    int find(uint32_t day, uint8_t index) const {
        for (int i = 0; i < count; ++i) if (items[i].day == day && items[i].index == index) return i;
        return -1;
    }
    // The website has another content under this event ID, so the answer cannot change
    // by itself. Only such an entry may make room.
    int oldestConflict() const {
        for (int i = 0; i < count; ++i) if (items[i].http == 409) return i;
        return -1;
    }
    RefusedStep step(uint32_t day, uint8_t index) const {
        if (find(day, index) >= 0) return RefusedStep::Listed;
        if (count < REFUSED_LIMIT) return RefusedStep::Add;
        return accepted && oldestConflict() >= 0 ? RefusedStep::Replace : RefusedStep::Hold;
    }
    void remove(int at) {
        for (int i = at + 1; i < count; ++i) items[i - 1] = items[i];
        items[--count] = Item{};
        dirty = true;
    }
    void add(uint32_t day, uint8_t index, uint16_t http, uint64_t due) {
        Item &item = items[count++];
        item.due = due;
        item.day = day;
        item.http = http;
        item.index = index;
        dirty = true;
    }
    void refusedAgain(int at, uint16_t http, uint64_t due) {
        if (items[at].http != http) dirty = true;
        items[at].http = http;
        items[at].due = due;
    }
    // The first entry that is due, or -1. Every offer moves its time, so all get a turn.
    int next(uint64_t now) const {
        for (int i = 0; i < count; ++i) if (items[i].due <= now) return i;
        return -1;
    }
    uint32_t oldestDay() const {
        uint32_t day = 0;
        for (int i = 0; i < count; ++i) if (!day || items[i].day < day) day = items[i].day;
        return day;
    }
    // The oldest day that still has something to deliver, for the retention warning.
    uint32_t openDay(uint32_t position) const {
        const uint32_t day = oldestDay();
        return day && day < position ? day : position;
    }
};

inline void refusedBytes(const RefusedRecords &list, uint32_t sequence, uint8_t out[REFUSED_SIZE]) {
    memset(out, 0, REFUSED_SIZE);
    memcpy(out, "IREF", 4);
    out[4] = 1;
    out[5] = list.count;
    put32(out + 6, sequence);
    for (int i = 0; i < list.count; ++i) {
        uint8_t *p = out + 10 + i * 7;
        put32(p, list.items[i].day);
        p[4] = list.items[i].index;
        p[5] = uint8_t(list.items[i].http);
        p[6] = uint8_t(list.items[i].http >> 8);
    }
    const uint16_t crc = crc16(out, REFUSED_SIZE - 2);
    out[REFUSED_SIZE - 2] = uint8_t(crc);
    out[REFUSED_SIZE - 1] = uint8_t(crc >> 8);
}
inline bool decodeRefused(const uint8_t data[REFUSED_SIZE], unsigned slots, RefusedRecords &out) {
    out = RefusedRecords{};
    if (memcmp(data, "IREF", 4) || data[4] != 1 || data[5] > REFUSED_LIMIT ||
        crc16(data, REFUSED_SIZE - 2) != (uint16_t(data[REFUSED_SIZE - 2]) | (uint16_t(data[REFUSED_SIZE - 1]) << 8))) return false;
    out.sequence = get32(data + 6);
    for (int i = 0; i < data[5]; ++i) {
        const uint8_t *p = data + 10 + i * 7;
        const uint32_t day = get32(p);
        if (p[4] >= slots || !validCaptureDayNumber(day)) return false;
        out.add(day, p[4], uint16_t(p[5] | (p[6] << 8)), 0);
    }
    out.dirty = false;
    return out.sequence != 0;
}

// Busy: a file cannot be read now, ask again, because a list that is written now
// would replace the unknown entries. Lost: files exist, but none holds a list.
enum class RefusedOrigin : uint8_t { Busy, Loaded, Fresh, Lost };
template<class FS>
RefusedOrigin findRefused(FS &fs, const char *const (&paths)[2], unsigned slots, RefusedRecords &out) {
    RefusedRecords banks[2];
    FileRead result[2];
    if (!readCursorBanks<REFUSED_SIZE>(fs, paths, [slots](const uint8_t *data, RefusedRecords &r) { return decodeRefused(data, slots, r); },
                                       banks, result)) return RefusedOrigin::Busy;
    const bool first = result[0] == FileRead::Valid, second = result[1] == FileRead::Valid;
    out = RefusedRecords{};
    if (!first && !second)
        return result[0] == FileRead::Absent && result[1] == FileRead::Absent ? RefusedOrigin::Fresh : RefusedOrigin::Lost;
    const uint8_t bank = first && (!second || banks[0].sequence >= banks[1].sequence) ? 0 : 1;
    out = banks[bank];
    out.bank = bank;
    return RefusedOrigin::Loaded;
}

}} // namespace fort::iot
