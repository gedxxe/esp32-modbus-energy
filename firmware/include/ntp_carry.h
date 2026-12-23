// SPDX-License-Identifier: GPL-3.0-only
#pragma once
// Keeps a valid NTP clock over a controlled software restart, so that a
// station without a usable DS3231 keeps recording when the network does not
// answer after the restart. The record lives in RTC_NOINIT memory and is used
// at most once. Pure: main.cpp passes the timers and the reset reason.
#include "clock_source.h"
#include <stddef.h>
#include <string.h>

namespace fort { namespace ntp_carry {

constexpr uint32_t MAGIC = 0x4350544EUL; // "NTPC" in memory order
constexpr uint64_t MAX_GAP_US = 5ULL * 60 * 1000000;
// magic 4, UTC seconds 4, milliseconds 2, age 4, RTC timer 8, checksum 2
constexpr size_t BYTES = 24;
struct Record { uint8_t bytes[BYTES]; };

inline uint16_t checksum(const uint8_t *data, size_t length) {
    uint16_t crc = 0xFFFF;
    for (size_t i = 0; i < length; ++i) {
        crc ^= data[i];
        for (unsigned bit = 0; bit < 8; ++bit) crc = (crc & 1) ? uint16_t((crc >> 1) ^ 0xA001) : uint16_t(crc >> 1);
    }
    return crc;
}

inline void put(uint8_t *p, uint64_t value, unsigned size) {
    for (unsigned i = 0; i < size; ++i) p[i] = uint8_t(value >> (8 * i));
}
inline uint64_t get(const uint8_t *p, unsigned size) {
    uint64_t value = 0;
    for (unsigned i = 0; i < size; ++i) value |= uint64_t(p[i]) << (8 * i);
    return value;
}

// Called directly before a controlled restart. Stores the UTC of `nowMs` and
// the age of the NTP answer behind it. Without a usable NTP answer (also when
// only the DS3231 gives the clock) the record is cleared.
inline bool store(const NtpSync &sample, uint64_t nowMs, uint64_t rtcUs, uint32_t offset, Record &out) {
    memset(out.bytes, 0, BYTES);
    uint32_t utc = 0;
    if (!sample.read(nowMs, offset, 0, utc)) return false;
    const uint64_t since = nowMs - sample.receivedMs;
    const uint64_t utcMs = uint64_t(sample.utc) * 1000 + since;
    const uint64_t age = sample.ageMs(nowMs);
    uint8_t *p = out.bytes;
    put(p, MAGIC, 4);
    put(p + 4, utcMs / 1000, 4);
    put(p + 8, utcMs % 1000, 2);
    put(p + 10, age, 4);
    put(p + 14, rtcUs, 8);
    put(p + 22, checksum(p, 22), 2);
    return true;
}

// Called once at every start, whatever the reset reason: the record is always
// cleared. It gives a sample only after a software reset, with a valid
// checksum, a restart shorter than MAX_GAP_US and a total age below the NTP
// limit. The sample's priorAgeMs carries the age of the real NTP answer.
inline bool take(Record &record, bool softwareReset, uint64_t rtcUs, uint64_t nowMs,
                 uint32_t offset, NtpSync &out) {
    uint8_t p[BYTES];
    memcpy(p, record.bytes, BYTES);
    memset(record.bytes, 0, BYTES);
    if (!softwareReset || get(p, 4) != MAGIC || get(p + 22, 2) != checksum(p, 22)) return false;
    const uint64_t stored = get(p + 14, 8);
    const uint32_t fraction = uint32_t(get(p + 8, 2));
    if (rtcUs < stored || rtcUs - stored >= MAX_GAP_US || fraction >= 1000) return false;
    const uint64_t elapsedMs = (rtcUs - stored) / 1000;
    const uint64_t age = get(p + 10, 4) + elapsedMs;
    if (age >= NTP_MAX_AGE_MS) return false;
    const uint64_t utcMs = get(p + 4, 4) * 1000 + fraction + elapsedMs;
    const uint32_t part = uint32_t(utcMs % 1000);
    NtpSync sample;
    // The sample's UTC holds at receivedMs, so whole seconds keep their phase.
    if (nowMs >= part) {
        sample.receivedMs = nowMs - part;
        sample.utc = uint32_t(utcMs / 1000);
        sample.priorAgeMs = uint32_t(age > part ? age - part : 0);
    } else {
        sample.receivedMs = nowMs + (1000 - part);
        sample.utc = uint32_t(utcMs / 1000 + 1);
        sample.priorAgeMs = uint32_t(age + (1000 - part));
    }
    if (!validClockEpoch(sample.utc, offset)) return false;
    out = sample;
    return true;
}

}} // namespace fort::ntp_carry
