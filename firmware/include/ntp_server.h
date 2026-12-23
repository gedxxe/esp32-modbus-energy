// SPDX-License-Identifier: GPL-3.0-only
#pragma once
// Optional time server that an operator sets over USB, for a network that does
// not reach the fixed servers of clock_source.h. Pure: main.cpp passes the
// storage, the timers and the size of the SNTP server table.
#include "clock_source.h"
#include "verified_record.h"

namespace fort { namespace ntp_server {

constexpr char KEY[] = "ntp_server"; // NVS namespace "fort"; absent = never set
constexpr size_t NAME_BYTES = 63;

// Four decimal numbers without leading zeros, a unicast address. lwIP reads
// forms such as "10.1" and "010.0.0.1" as other addresses, so they are refused.
inline bool validIpv4(const char *text) {
    unsigned parts = 0, first = 0;
    for (const char *p = text;; ++p) {
        unsigned value = 0, digits = 0;
        for (; *p >= '0' && *p <= '9'; ++p, ++digits) {
            if (digits == 3 || (digits && !value)) return false;
            value = value * 10 + unsigned(*p - '0');
        }
        if (!digits || value > 255) return false;
        if (!parts++) first = value;
        if (!*p) break;
        if (*p != '.' || parts == 4) return false;
    }
    return parts == 4 && first >= 1 && first <= 223 && first != 127;
}

// "" when the name can be stored, otherwise a short error code. No scheme,
// port, path or IPv6 address: ':' and '/' are not part of a host name.
inline const char *nameIssue(const char *name) {
    const size_t length = name ? strlen(name) : 0;
    if (!length) return "time_server_empty";
    if (length > NAME_BYTES) return "time_server_too_long";
    const char *label = name;
    for (const char *p = name;; ++p) {
        if (!*p || *p == '.') {
            if (p == label || *label == '-' || p[-1] == '-') return "time_server_invalid";
            if (!*p) break;
            label = p + 1;
        } else if (!((*p >= 'a' && *p <= 'z') || (*p >= 'A' && *p <= 'Z') || (*p >= '0' && *p <= '9') || *p == '-')) {
            return "time_server_invalid";
        }
    }
    // lwIP takes a last label of digits, or one in 0x form, as part of an address.
    const bool numeric = strspn(label, "0123456789") == strlen(label) ||
                         (label[0] == '0' && (label[1] == 'x' || label[1] == 'X'));
    return numeric && !validIpv4(name) ? "time_server_invalid" : "";
}

// The set server first, then the fixed ones as far as the SNTP table has room.
// Without a set server the list is exactly the fixed one.
inline size_t list(const char *configured, const char **out, size_t capacity) {
    size_t count = 0;
    if (configured && *configured && count < capacity) out[count++] = configured;
    for (const char *fixed : NTP_SERVERS)
        if (count < capacity) out[count++] = fixed;
    return count;
}

// lwIP does not ask a server again that once answered with stratum 0, which a
// server that is not synchronised itself does. A new start of SNTP clears that.
constexpr uint32_t ANSWER_WAIT_MS = 15UL * 60 * 1000;
inline bool restartDue(bool configured, uint64_t startedMs, uint64_t lastAnswerMs, uint64_t now, uint32_t pollMs) {
    const uint64_t due = lastAnswerMs >= startedMs ? lastAnswerMs + pollMs + ANSWER_WAIT_MS : startedMs + ANSWER_WAIT_MS;
    return configured && now >= due;
}

enum class Load : uint8_t { None, Set, Invalid };
template <class Store>
Load load(Store &store, char (&out)[NAME_BYTES + 1]) {
    memset(out, 0, sizeof(out));
    if (!store.isKey(KEY)) return Load::None;
    const size_t size = store.getBytesLength(KEY);
    if (size && size <= NAME_BYTES && store.getBytes(KEY, out, size) == size &&
        strlen(out) == size && !*nameIssue(out)) return Load::Set;
    memset(out, 0, sizeof(out));
    return Load::Invalid;
}

// An empty name removes the server. "" when done, otherwise an error code. A
// name that is not valid leaves the stored one unchanged.
template <class Store>
const char *save(Store &store, const char *name) {
    if (!*name) return !store.isKey(KEY) || store.remove(KEY) ? "" : "time_server_storage_failed";
    const char *issue = nameIssue(name);
    if (*issue) return issue;
    char verify[NAME_BYTES];
    return verifiedPut(store, KEY, name, verify, strlen(name)) ? "" : "time_server_storage_failed";
}

}} // namespace fort::ntp_server
