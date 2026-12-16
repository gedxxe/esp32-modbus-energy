// SPDX-License-Identifier: GPL-3.0-only
#pragma once
// Pure station-side records for the Adaptive-LoRa wire-v7 client: the selected
// LoRa stack, the provisioned client credential and the LoRa delivery cursor.
// No Arduino, NVS, LittleFS or upstream Adaptive-LoRa includes: native C++11.
// The credential checks are a pre-write gate only. At runtime the vendored
// upstream NvsConfigStore::load and SecureLink::load remain the authority.
#include "checkpoint_log.h"
#include "flow_hourly.h"
#include "lora_protocol.h"
#include "verified_record.h"
#include <stddef.h>
#include <stdint.h>
#include <string.h>

namespace fort { namespace adaptive {

// ---------------------------------------------------------------------------
// Selected LoRa stack and telemetry policy (NVS keys lstk_a / lstk_b, "fort").
enum Stack : uint8_t { STACK_V1 = 0, STACK_ADAPTIVE = 1 };
enum TelemetryPolicy : uint8_t {
    TELEMETRY_OFF = 0, TELEMETRY_WHEN_HTTPS_OFFLINE = 1, TELEMETRY_ALWAYS = 2
};
constexpr uint16_t MIN_TELEMETRY_MINUTES = 10, MAX_TELEMETRY_MINUTES = 1440;
constexpr size_t STACK_RECORD_SIZE = 16;

struct StackSettings {
    uint8_t stack = STACK_V1, policy = TELEMETRY_WHEN_HTTPS_OFFLINE;
    uint16_t minutes = MIN_TELEMETRY_MINUTES;
};

inline bool validStack(const StackSettings &s) {
    return s.stack <= STACK_ADAPTIVE && s.policy <= TELEMETRY_ALWAYS &&
           s.minutes >= MIN_TELEMETRY_MINUTES && s.minutes <= MAX_TELEMETRY_MINUTES;
}
inline bool sameStack(const StackSettings &a, const StackSettings &b) {
    return a.stack == b.stack && a.policy == b.policy && a.minutes == b.minutes;
}

inline void encodeStack(const StackSettings &s, uint32_t generation,
                        uint8_t (&p)[STACK_RECORD_SIZE]) {
    memset(p, 0, sizeof(p));
    memcpy(p, "LSK1", 4);
    p[4] = 1; p[5] = s.stack; p[6] = s.policy; p[7] = 0;
    lora::put16(p + 8, s.minutes);
    lora::put32(p + 10, generation);
    lora::put16(p + 14, lora::checksum(p, 14));
}

inline bool decodeStack(const uint8_t *p, size_t n, StackSettings &out, uint32_t &generation) {
    if (!p || n != STACK_RECORD_SIZE || memcmp(p, "LSK1", 4) || p[4] != 1 || p[7] ||
        lora::get16(p + 14) != lora::checksum(p, 14) || !lora::get32(p + 10)) return false;
    StackSettings s;
    s.stack = p[5]; s.policy = p[6]; s.minutes = lora::get16(p + 8);
    if (!validStack(s)) return false;
    out = s; generation = lora::get32(p + 10);
    return true;
}

// Two banks with a generation counter, the same scheme as lora::SettingsStore.
// Absent records mean defaults (wire v1). A present but unreadable pair also
// selects wire v1 and sets corrupt, so a damaged record never enables the
// Adaptive stack by guesswork.
class StackStore {
 public:
    StackSettings settings{};
    uint32_t generation = 0;
    int8_t bank = -1;
    bool corrupt = false;

    template<class Backend> bool load(Backend &b) {
        settings = StackSettings{}; generation = 0; bank = -1; corrupt = false;
        uint8_t bytes[STACK_RECORD_SIZE];
        bool any = false;
        for (unsigned i = 0; i < 2; ++i) {
            const char *key = i ? "lstk_b" : "lstk_a";
            if (!b.isKey(key)) continue;
            any = true;
            StackSettings s; uint32_t gen = 0;
            if (b.getBytesLength(key) != STACK_RECORD_SIZE ||
                b.getBytes(key, bytes, sizeof(bytes)) != sizeof(bytes) ||
                !decodeStack(bytes, sizeof(bytes), s, gen)) continue;
            if (bank < 0 || int32_t(gen - generation) > 0) {
                settings = s; generation = gen; bank = int8_t(i);
            }
        }
        corrupt = any && bank < 0;
        return !corrupt;
    }

    template<class Backend> bool save(Backend &b, const StackSettings &s) {
        if (!validStack(s)) return false;
        uint32_t gen = generation + 1;
        if (!gen) gen = 1;
        uint8_t bytes[STACK_RECORD_SIZE], verify[STACK_RECORD_SIZE];
        encodeStack(s, gen, bytes);
        const char *key = bank == 0 ? "lstk_b" : "lstk_a";
        if (!verifiedPut(b, key, bytes, verify, sizeof(bytes))) return false;
        settings = s; generation = gen; bank = bank == 0 ? 1 : 0; corrupt = false;
        return true;
    }

};

// ---------------------------------------------------------------------------
// Client credential produced by upstream tools/secure_provision.py (CSV mode).
// Device blob: upstream src/common/config/device_config.cpp encodeConfig().
// v7 record: upstream src/app/secure_link.cpp SecureLink::load() layout.
constexpr size_t CONFIG_BLOB_SIZE = 24, GENERATION_BYTES = 16, PUBLIC_KEY_BYTES = 65,
                 PAIR_KEY_BYTES = 16, RECORD_PREFIX = 12 + GENERATION_BYTES,
                 CLIENT_RECORD_SIZE = RECORD_PREFIX + PUBLIC_KEY_BYTES + PAIR_KEY_BYTES,
                 PROFILE_SIZE = 36, BOUND_SIZE = CLIENT_RECORD_SIZE + 32,
                 MAX_CREDENTIAL_CSV = 1024;
constexpr char EXPERIMENT_KEY[] = "client4";
struct ProfilePair {
    uint8_t device[PROFILE_SIZE] = {};
    uint8_t record[BOUND_SIZE] = {};
};
constexpr uint16_t REGISTRY_LIMIT = 128;          // multiclient::kPopulationLimit
constexpr uint32_t MIN_INTERVAL_MS = 1000, MAX_INTERVAL_MS = 3600000;  // kMin/kMaxHelloIntervalMs
constexpr char CONFIG_NAMESPACE[] = "alora_v7cfg", CONFIG_KEY[] = "device";
constexpr char CREDENTIAL_NAMESPACE[] = "alora_sec", CREDENTIAL_KEY[] = "v7";

struct Credential {
    uint16_t network = 0, gateway = 0, node = 0;
    uint8_t clients = 0;
    uint32_t tag = 0;       // FNV-1a over the generation: an identifier, not a secret or MAC
    uint32_t identity = 0;  // FNV-1a over network, gateway, node and generation
    uint8_t device[PROFILE_SIZE] = {};
    uint8_t record[BOUND_SIZE] = {};
};

// floor4 originally stored only generation and floor. Append the six wire
// identity bytes so equal generations on different networks stay independent.
constexpr size_t LEGACY_FLOOR_SIZE = GENERATION_BYTES + 4;
constexpr size_t FLOOR_SIZE = LEGACY_FLOOR_SIZE + 6;

inline uint32_t readSessionFloor(const uint8_t *bytes, size_t size, const uint8_t *record) {
    if (size != LEGACY_FLOOR_SIZE && size != FLOOR_SIZE) return 0;
    if (memcmp(bytes, record + 12, GENERATION_BYTES) ||
        (size == FLOOR_SIZE && memcmp(bytes + LEGACY_FLOOR_SIZE, record + 5, 6))) return 0;
    return lora::get32(bytes + GENERATION_BYTES);
}

inline void bindSessionFloor(uint8_t (&bytes)[FLOOR_SIZE], const uint8_t *record) {
    memcpy(bytes, record + 12, GENERATION_BYTES);
    memcpy(bytes + LEGACY_FLOOR_SIZE, record + 5, 6);
}

inline uint32_t fnv1a(const uint8_t *p, size_t n, uint32_t hash = 2166136261u) {
    for (size_t i = 0; i < n; ++i) hash = (hash ^ p[i]) * 16777619u;
    return hash;
}

// Upstream src/common/protocol/multiclient_protocol.h:159-164.
inline uint16_t registryPosition(uint16_t id, uint16_t gateway) {
    return uint16_t(id - (id > gateway ? 2 : 1));
}
inline bool registeredClient(uint16_t id, uint16_t gateway, uint16_t count) {
    return id && id != gateway && registryPosition(id, gateway) < count;
}

inline bool allZero(const uint8_t *p, size_t n) {
    uint8_t any = 0;
    for (size_t i = 0; i < n; ++i) any |= p[i];
    return !any;
}

// Validates the two NVS blobs a client stores. Returns nullptr when valid.
inline const char *validateCredential(const uint8_t *device, size_t deviceSize,
                                      const uint8_t *record, size_t recordSize,
                                      Credential &out) {
    const bool profiled = deviceSize == PROFILE_SIZE;
    if (!device || (!profiled && deviceSize != CONFIG_BLOB_SIZE)) return "credential_device_length";
    if (lora::get32(device) != 0x4344464Du || device[7] ||
        (!profiled && lora::get16(device + 14)) ||
        fnv1a(device, deviceSize - 4) != lora::get32(device + deviceSize - 4)) return "credential_device_corrupt";
    if (lora::get16(device + 4) != (profiled ? 3 : 1)) return "unsupported_schema";
    const uint8_t role = device[6];
    const uint16_t network = lora::get16(device + 8), node = lora::get16(device + 10),
                   gateway = lora::get16(device + 12);
    const uint32_t interval = lora::get32(device + 16);
    if (role == 1) return "gateway_credential_refused";
    if (role != 2) return "invalid_role";
    if (!network) return "invalid_network_id";
    if (!node || node == 65535) return "invalid_node_id";
    if (!gateway || gateway == 65535) return "invalid_gateway_id";
    if (node == gateway) return "client_id_conflict";
    if (interval < MIN_INTERVAL_MS || interval > MAX_INTERVAL_MS) return "invalid_hello_interval";
    if (!record || recordSize < 12) return "security_invalid_length";
    if (memcmp(record, profiled ? "AL08" : "AL07", 4)) return "security_invalid_record";
    if (record[4] == 1) return "gateway_credential_refused";
    if (record[4] != 2 || lora::get16(record + 5) != network ||
        lora::get16(record + 7) != gateway || lora::get16(record + 9) != node)
        return "security_invalid_record";
    if (recordSize != (profiled ? BOUND_SIZE : CLIENT_RECORD_SIZE)) return "security_invalid_length";
    const uint8_t clients = record[11];
    if (!clients || clients > REGISTRY_LIMIT || !registeredClient(node, gateway, clients))
        return "security_invalid_registry";
    if (allZero(record + 12, GENERATION_BYTES)) return "security_invalid_record";
    if (record[RECORD_PREFIX] != 0x04) return "security_invalid_public_key";
    if (allZero(record + RECORD_PREFIX + PUBLIC_KEY_BYTES, PAIR_KEY_BYTES)) return "security_missing_key";
    Credential c;
    c.network = network; c.gateway = gateway; c.node = node; c.clients = clients;
    c.tag = fnv1a(record + 12, GENERATION_BYTES);
    uint8_t ids[6];
    lora::put16(ids, network); lora::put16(ids + 2, gateway); lora::put16(ids + 4, node);
    c.identity = fnv1a(record + 12, GENERATION_BYTES, fnv1a(ids, sizeof(ids)));
    memcpy(c.device, device, deviceSize);
    memcpy(c.record, record, recordSize);
    out = c;
    return nullptr;
}

namespace detail {
inline int hexValue(char c) {
    if (c >= '0' && c <= '9') return c - '0';
    if (c >= 'a' && c <= 'f') return c - 'a' + 10;
    if (c >= 'A' && c <= 'F') return c - 'A' + 10;
    return -1;
}
// Reads one line without its terminator; accepts LF or CRLF only.
inline bool nextLine(const char *text, size_t size, size_t &at, const char *&line, size_t &length) {
    if (at >= size) return false;
    line = text + at;
    size_t end = at;
    while (end < size && text[end] != '\n') ++end;
    length = end - at;
    if (length && line[length - 1] == '\r') --length;
    for (size_t i = 0; i < length; ++i)
        if (line[i] == '\r' || line[i] == '\0') return false;
    at = end < size ? end + 1 : end;
    return true;
}
inline bool exact(const char *line, size_t length, const char *expected) {
    return strlen(expected) == length && !memcmp(line, expected, length);
}
// "<prefix><hex>" into out; returns decoded byte count or 0 on any error.
inline size_t hexField(const char *line, size_t length, const char *prefix,
                       uint8_t *out, size_t capacity) {
    const size_t p = strlen(prefix);
    if (length <= p || memcmp(line, prefix, p) || (length - p) % 2 || (length - p) / 2 > capacity)
        return 0;
    const size_t n = (length - p) / 2;
    for (size_t i = 0; i < n; ++i) {
        const int hi = hexValue(line[p + 2 * i]), lo = hexValue(line[p + 2 * i + 1]);
        if (hi < 0 || lo < 0) return 0;
        out[i] = uint8_t(hi << 4 | lo);
    }
    return n;
}
} // namespace detail

// Parses the exact client-<id>.csv from upstream secure_provision.py. A gateway
// file is refused as soon as its device row identifies role 1, before any size
// limit, so the operator sees why. Never logs or returns the pair key.
inline const char *parseCredentialCsv(const char *text, size_t size, Credential &out) {
    if (!text || !size) return "credential_empty";
    size_t at = 0, length = 0;
    const char *line = nullptr;
    if (!detail::nextLine(text, size, at, line, length) ||
        !detail::exact(line, length, "key,type,encoding,value")) return "credential_format";
    if (!detail::nextLine(text, size, at, line, length) ||
        !detail::exact(line, length, "alora_v7cfg,namespace,,")) return "credential_format";
    uint8_t device[PROFILE_SIZE];
    if (!detail::nextLine(text, size, at, line, length)) return "credential_format";
    const size_t deviceSize = detail::hexField(line, length, "device,data,hex2bin,", device, sizeof(device));
    if (deviceSize != CONFIG_BLOB_SIZE && deviceSize != PROFILE_SIZE)
        return "credential_format";
    if (device[6] == 1) return "gateway_credential_refused";
    if (size > MAX_CREDENTIAL_CSV) return "credential_too_large";
    if (!detail::nextLine(text, size, at, line, length) ||
        !detail::exact(line, length, "alora_sec,namespace,,")) return "credential_format";
    uint8_t record[BOUND_SIZE];
    if (!detail::nextLine(text, size, at, line, length)) return "credential_format";
    const size_t recordSize = detail::hexField(line, length, "v7,data,hex2bin,", record, sizeof(record));
    if (!recordSize || (deviceSize == CONFIG_BLOB_SIZE && recordSize > CLIENT_RECORD_SIZE)) return "credential_format";
    // nextLine() already consumed the single optional final line ending.
    if (at < size) return "credential_format";
    return validateCredential(device, deviceSize, record, recordSize, out);
}

// ---------------------------------------------------------------------------
// LoRa delivery cursor: the last durable record ACCEPTED by the Adaptive link.
enum Stream : uint8_t { STREAM_POWER = 1, STREAM_GAS = 3 };
constexpr size_t CURSOR_SIZE = 24;

struct Cursor {
    uint8_t stream = 0, index = 0;
    uint32_t day = 0, sequence = 0, identity = 0;
};

inline bool validCursorPosition(uint8_t stream, uint32_t day, uint8_t index) {
    if (stream == STREAM_POWER) return index < CAPTURE_COUNT && validCaptureDayNumber(day);
    if (stream == STREAM_GAS)
        return index < flow_meter::HOURS_PER_DAY && day >= CLOCK_MIN_UTC / 86400 &&
               day <= CLOCK_MAX_UTC / 86400;
    return false;
}

inline bool encodeCursor(const Cursor &c, uint8_t (&p)[CURSOR_SIZE]) {
    if (!validCursorPosition(c.stream, c.day, c.index) || !c.sequence) return false;
    memset(p, 0, sizeof(p));
    memcpy(p, "LACK", 4);
    p[4] = 1; p[5] = c.stream; p[6] = c.index; p[7] = 0;
    lora::put32(p + 8, c.day);
    lora::put32(p + 12, c.sequence);
    lora::put32(p + 16, c.identity);
    lora::put16(p + 22, lora::checksum(p, 22));
    return true;
}

// A cursor written for another credential identity or stream is ignored: a new
// credential starts a new delivery history (the website deduplicates re-sent
// durable events by device_id and event_id).
inline bool decodeCursor(const uint8_t *p, size_t n, uint8_t stream, uint32_t identity, Cursor &out) {
    if (!p || n != CURSOR_SIZE || memcmp(p, "LACK", 4) || p[4] != 1 || p[7] ||
        lora::get16(p + 20) || lora::get16(p + 22) != lora::checksum(p, 22)) return false;
    Cursor c;
    c.stream = p[5]; c.index = p[6];
    c.day = lora::get32(p + 8); c.sequence = lora::get32(p + 12); c.identity = lora::get32(p + 16);
    if (c.stream != stream || c.identity != identity || !c.sequence ||
        !validCursorPosition(c.stream, c.day, c.index)) return false;
    out = c;
    return true;
}

}} // namespace fort::adaptive
