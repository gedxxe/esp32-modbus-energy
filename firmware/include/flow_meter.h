// SPDX-License-Identifier: GPL-3.0-only
#pragma once
#include <math.h>
#include <stddef.h>
#include <stdint.h>
#include <string.h>

namespace fort { namespace flow_meter {
enum Source : uint8_t { POWER, FLOW };
constexpr uint8_t SLAVE = 1, WORD_COUNT = 12, TRACE_PROFILE = 254;
constexpr uint32_t BAUD = 9600, GAUGE_MAX = 10000000;
constexpr uint16_t ADDRESS = 0, RESPONSE_MS = 450;
constexpr uint32_t POLL_MS = 1000, RETRY_MS = 5000, FRESH_MS = 3500;

struct Settings {
    Source source = POWER;
    uint32_t gaugeMax = 50;
};

// The containing SettingsBank supplies the CRC and generation.
constexpr size_t SETTINGS_BYTES = 6;
inline bool valid(const Settings &settings) {
    return (settings.source == POWER || settings.source == FLOW) &&
           settings.gaugeMax >= 1 && settings.gaugeMax <= GAUGE_MAX;
}
inline void encode(const Settings &settings, uint8_t *bytes) {
    bytes[0] = 1;
    bytes[1] = uint8_t(settings.source);
    for (unsigned i = 0; i < 4; ++i) bytes[i + 2] = uint8_t(settings.gaugeMax >> (8 * i));
}
inline bool decodeSettings(const uint8_t *bytes, size_t size, Settings &settings) {
    if (size != SETTINGS_BYTES || bytes[0] != 1 || bytes[1] > FLOW) return false;
    Settings next;
    next.source = Source(bytes[1]);
    next.gaugeMax = 0;
    for (unsigned i = 0; i < 4; ++i) next.gaugeMax |= uint32_t(bytes[i + 2]) << (8 * i);
    if (!valid(next)) return false;
    settings = next;
    return true;
}

struct Sample {
    float temperature = 0, pressure = 0, actual = 0, standard = 0;
    double total = 0;
};

inline float decodeCDAB(const uint8_t *bytes) {
    const uint32_t bits = (uint32_t(bytes[2]) << 24) | (uint32_t(bytes[3]) << 16) |
                          (uint32_t(bytes[0]) << 8) | uint32_t(bytes[1]);
    float value;
    static_assert(sizeof(value) == sizeof(bits), "IEEE Float32 required");
    memcpy(&value, &bits, sizeof(value));
    return value;
}
inline bool decodeSample(const uint8_t (&bytes)[WORD_COUNT * 2], Sample &sample) {
    Sample next;
    next.temperature = decodeCDAB(bytes);
    next.pressure = decodeCDAB(bytes + 4);
    next.actual = decodeCDAB(bytes + 8);
    next.standard = decodeCDAB(bytes + 12);
    const float high = decodeCDAB(bytes + 16), low = decodeCDAB(bytes + 20);
    if (!isfinite(next.temperature) || !isfinite(next.pressure) ||
        !isfinite(next.actual) || !isfinite(next.standard) ||
        !isfinite(high) || !isfinite(low) || high < 0 || high > 10000000 ||
        floorf(high) != high || low < 0 || low >= 100) return false;
    next.total = double(high) * 100.0 + double(low);
    sample = next;
    return true;
}

struct Live {
    Sample sample{};
    uint32_t receivedAt = 0, completedAt = 0;
    uint8_t failures = 0;
    bool attempted = false, accepted = false;

    bool due(uint32_t now) const {
        return !attempted || uint32_t(now - completedAt) >= (failures >= 3 ? RETRY_MS : POLL_MS);
    }
    bool fresh(uint32_t now) const {
        return accepted && uint32_t(now - receivedAt) <= FRESH_MS;
    }
    void accept(const Sample &next, uint32_t now) {
        sample = next;
        completedAt = receivedAt = now;
        attempted = accepted = true;
        failures = 0;
    }
    void reject(uint32_t now) {
        completedAt = now;
        attempted = true;
        accepted = false;
        if (failures < 3) ++failures;
    }
};
}} // namespace fort::flow_meter
