// SPDX-License-Identifier: GPL-3.0-only
// Position of the HTTPS upload in the stored records, kept in two files that
// are written in turn. Records up to the position were delivered over HTTPS and
// are not sent again, whatever the registration is now. The records after it go
// to the current card. The position does not know what went over LoRa, so a new
// card can receive those records as well.
#pragma once
#include "archive_file.h"
#include "checkpoint_log.h"
#include "iot_contract.h"
#include "uplink_policy.h"

namespace fort { namespace iot {

constexpr size_t CURSOR_SIZE = 20;
struct Cursor {
    uint32_t day = 0, sequence = 0, registration = 0;
    uint8_t index = 255, bank = 0;
};

inline void put32(uint8_t *p, uint32_t v) {
    for (unsigned i = 0; i < 4; ++i) p[i] = uint8_t(v >> (8 * i));
}
inline uint32_t get32(const uint8_t *p) {
    return uint32_t(p[0]) | (uint32_t(p[1]) << 8) | (uint32_t(p[2]) << 16) | (uint32_t(p[3]) << 24);
}
inline void cursorBytes(const Cursor &c, uint8_t out[CURSOR_SIZE]) {
    memset(out, 0, CURSOR_SIZE);
    memcpy(out, "IACK", 4);
    out[4] = 1;
    out[5] = c.index;
    put32(out + 6, c.day);
    put32(out + 10, c.sequence);
    put32(out + 14, c.registration);
    const uint16_t crc = crc16(out, CURSOR_SIZE - 2);
    out[18] = uint8_t(crc);
    out[19] = uint8_t(crc >> 8);
}
inline bool decodeCursor(const uint8_t data[CURSOR_SIZE], unsigned slots, Cursor &out) {
    if (memcmp(data, "IACK", 4) || data[4] != 1 || data[5] >= slots ||
        crc16(data, CURSOR_SIZE - 2) != (uint16_t(data[18]) | (uint16_t(data[19]) << 8))) return false;
    out.index = data[5];
    out.day = get32(data + 6);
    out.sequence = get32(data + 10);
    out.registration = get32(data + 14);
    return validCaptureDayNumber(out.day) && out.sequence != 0;
}

// Busy: a file cannot be read now, ask again. Every other answer lets uploads
// start. Fresh: no file. Lost: files exist, but none holds a position. Both
// start with the oldest retained record; the website keeps one copy per event.
enum class CursorOrigin : uint8_t { Busy, Own, OtherRegistration, Fresh, Lost };
template<class FS>
CursorOrigin findCursor(FS &fs, const char *const (&paths)[2], unsigned slots, uint32_t registration, Cursor &out) {
    Cursor banks[2];
    FileRead result[2];
    if (!readCursorBanks<CURSOR_SIZE>(fs, paths, [slots](const uint8_t *data, Cursor &c) { return decodeCursor(data, slots, c); },
                                      banks, result)) return CursorOrigin::Busy;
    const bool first = result[0] == FileRead::Valid, second = result[1] == FileRead::Valid;
    out = Cursor{};
    if (!first && !second)
        return result[0] == FileRead::Absent && result[1] == FileRead::Absent ? CursorOrigin::Fresh : CursorOrigin::Lost;
    const uint8_t bank = first && (!second || banks[0].sequence >= banks[1].sequence) ? 0 : 1;
    out = banks[bank];
    out.bank = bank;
    return out.registration == registration ? CursorOrigin::Own : CursorOrigin::OtherRegistration;
}
// The search has an answer. A lost position counts as well: the upload starts at
// the oldest record then, so setting the clock back cannot hide a record that
// was never sent. Without this, a clock ahead of the website stays wrong for
// good, because the receipt that would verify the position never comes.
inline bool settled(CursorOrigin origin) { return origin != CursorOrigin::Busy; }
// The next save goes to the other file and names the current registration.
inline Cursor nextCursor(const Cursor &from, uint32_t day, uint8_t index, uint32_t registration) {
    Cursor next = from;
    next.day = day;
    next.index = index;
    next.registration = registration;
    next.sequence = from.sequence + 1;
    if (!next.sequence) next.sequence = 1;
    next.bank = from.bank == 0 ? 1 : 0;
    return next;
}

// Last delivered record of one path, in power checkpoints or in gas hours.
struct Position {
    uint32_t day = 0;
    uint8_t index = 0;
    bool known = false, gas = false;
};
// Where a LoRa scan starts: after the later of the two positions, because HTTPS
// has finished with every record up to its position: confirmed, passed for good
// because it was damaged or cannot be sent, or refused (refused_records.h). An HTTPS position that is not known, or
// that counts the other kind of record, changes nothing.
// Never use this for HTTPS: a record that LoRa delivered may have reached only
// the Gateway.
inline Position loraStart(const Position &lora, const Position &https) {
    if (!https.known || !https.day || https.gas != lora.gas) return lora;
    return !lora.known || later(https.day, https.index, lora.day, lora.index) ? https : lora;
}

// What a LoRa scan does with one stored record. Wait ends the scan with nothing
// chosen: the record is from the future, and so are all records behind it. When a
// Gateway accepts it, the position would pass what is captured until then.
enum class LoraPick : uint8_t { Next, Offer, Wait };
inline LoraPick loraPick(const Position &from, uint32_t day, uint8_t index, uint32_t captured, uint32_t utc) {
    if (!captured || (from.known && !later(day, index, from.day, from.index))) return LoraPick::Next;
    return fromFuture(captured, utc) ? LoraPick::Wait : LoraPick::Offer;
}

}} // namespace fort::iot
