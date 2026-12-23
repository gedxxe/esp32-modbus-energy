// SPDX-License-Identifier: GPL-3.0-only
// The time server set over USB: name check, order, storage and SNTP restart.
#include <cstdio>
#include <cstdlib>
#include <map>
#include <string>
#include "ntp_server.h"

#define CHECK(x) do { if (!(x)) { std::fprintf(stderr, "FAIL line %d: %s\n", __LINE__, #x); std::exit(1); } } while (0)

using namespace fort;
using namespace fort::ntp_server;

namespace {
struct Store {
    std::map<std::string, std::string> values;
    bool failWrite = false, failRemove = false, corrupt = false;
    bool isKey(const char *key) const { return values.count(key) != 0; }
    bool remove(const char *key) { return !failRemove && values.erase(key) == 1; }
    size_t putBytes(const char *key, const void *bytes, size_t size) {
        if (failWrite) return 0;
        values[key] = std::string(static_cast<const char *>(bytes), size);
        if (corrupt) values[key][0] ^= 1;
        return size;
    }
    size_t getBytesLength(const char *key) const { return isKey(key) ? values.at(key).size() : 0; }
    size_t getBytes(const char *key, void *out, size_t size) const {
        if (getBytesLength(key) > size) return 0;
        memcpy(out, values.at(key).data(), values.at(key).size());
        return values.at(key).size();
    }
};
bool ok(const char *name) { return !*nameIssue(name); }

void names() {
    for (const char *name : {"192.0.2.10", "198.51.100.1", "223.255.255.254", "ntp.example.invalid",
                             "ntp", "NTP-1.example.invalid", "1.pool.example.invalid", "10.example", "a.b",
                             "3com.example.invalid", "ntp2"})
        if (!ok(name)) { std::fprintf(stderr, "FAIL refused: %s\n", name); std::exit(1); }
    for (const char *name : {"", " ", "ntp server", "192.0.2.10:123", "ntp.example.invalid:123", "ntp://192.0.2.10",
                             "https://ntp.example.invalid/", "ntp/1", "user@ntp", ".ntp", "ntp.", "ntp..invalid",
                             "-ntp", "ntp-", "a.-b", "a-.b", "ntp_1", "ntp\t", "ntp\x7f", "nt\xc3\xa9",
                             "2001:db8::1", "[2001:db8::1]",
                             // Addresses that lwIP would read as something else, or that name no server.
                             "10", "10.1", "192.0.2", "192.0.2.10.5", "192.0.2.256", "192.0.2.010", "192.0.2.00",
                             "192.0.2.", "0.0.0.0", "0.1.2.3", "127.0.0.1", "224.0.1.1", "255.255.255.255",
                             "0x7f000001", "192.0.2.0x10", "1.2.3.4444", "a.1", "4294967297"})
        if (ok(name)) { std::fprintf(stderr, "FAIL accepted: %s\n", name); std::exit(1); }
    CHECK(!ok(nullptr));
    CHECK(ok(std::string(63, 'a').c_str()));
    CHECK(!strcmp(nameIssue(std::string(64, 'a').c_str()), "time_server_too_long"));
}

void order() {
    const char *out[4] = {};
    // Never set: exactly the fixed servers in the fixed order.
    for (const char *none : {static_cast<const char *>(nullptr), ""}) {
        CHECK(list(none, out, 3) == 3);
        for (unsigned i = 0; i < 3; ++i) CHECK(out[i] == NTP_SERVERS[i]);
    }
    CHECK(list("192.0.2.10", out, 3) == 3);
    CHECK(!strcmp(out[0], "192.0.2.10") && out[1] == NTP_SERVERS[0] && out[2] == NTP_SERVERS[1]);
    CHECK(list("192.0.2.10", out, 4) == 4 && out[3] == NTP_SERVERS[2]);
    CHECK(list("192.0.2.10", out, 1) == 1 && list("192.0.2.10", out, 0) == 0);
}

void storage() {
    Store store;
    char name[NAME_BYTES + 1];
    CHECK(load(store, name) == Load::None && !*name);
    CHECK(!*save(store, "") && store.values.empty()); // nothing to remove
    CHECK(!*save(store, "ntp.example.invalid"));
    CHECK(load(store, name) == Load::Set && !strcmp(name, "ntp.example.invalid"));
    // A name that is not valid keeps the stored one.
    CHECK(!strcmp(save(store, "192.0.2.10:123"), "time_server_invalid"));
    CHECK(load(store, name) == Load::Set && !strcmp(name, "ntp.example.invalid"));
    CHECK(!*save(store, "192.0.2.10") && load(store, name) == Load::Set && !strcmp(name, "192.0.2.10"));
    const std::string longest(63, 'a');
    CHECK(!*save(store, longest.c_str()) && load(store, name) == Load::Set && name == longest);
    store.failRemove = true;
    CHECK(!strcmp(save(store, ""), "time_server_storage_failed"));
    store.failRemove = false;
    CHECK(!*save(store, "") && load(store, name) == Load::None);
    store.failWrite = true;
    CHECK(!strcmp(save(store, "ntp"), "time_server_storage_failed"));
    store.failWrite = false;
    store.corrupt = true;
    CHECK(!strcmp(save(store, "ntp"), "time_server_storage_failed"));
    // Unusable bytes are reported and never handed to SNTP.
    for (const std::string &bytes : {std::string(), std::string(64, 'a'), std::string("a b"), std::string("ntp\0x", 5)}) {
        store.values[KEY] = bytes;
        CHECK(load(store, name) == Load::Invalid && !*name);
    }
}

void restart() {
    constexpr uint32_t POLL = 10800000, WAIT = ANSWER_WAIT_MS;
    // Never for a station without a set server.
    CHECK(!restartDue(false, 1000, 0, 1000 + 100ULL * POLL, POLL));
    // No answer since the start.
    CHECK(!restartDue(true, 1000, 0, 1000 + WAIT - 1, POLL));
    CHECK(restartDue(true, 1000, 0, 1000 + WAIT, POLL));
    // An answer from before the start, also one carried over a restart, does not count.
    CHECK(restartDue(true, 5000, 4999, 5000 + WAIT, POLL));
    // After an answer the next one is due a poll later.
    CHECK(!restartDue(true, 1000, 9000, 9000 + POLL + WAIT - 1, POLL));
    CHECK(restartDue(true, 1000, 9000, 9000 + POLL + WAIT, POLL));
}
} // namespace

int main() {
    names();
    order();
    storage();
    restart();
    std::puts("PASS: time server over USB: host name and IPv4 check, asked first, fixed list unchanged without it, verified storage, SNTP started again without an answer");
    return 0;
}
