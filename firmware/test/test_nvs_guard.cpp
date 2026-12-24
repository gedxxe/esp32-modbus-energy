// SPDX-License-Identifier: GPL-3.0-only
// Settings memory: a read that fails is never "absent" or an older bank, nothing is
// written over it, a write that does not fit is not tried, and old keys go one by one.
#include "nvs_guard.h"
#include "adaptive_lora_store.h"
#include "checkpoint_log.h"
#include "flow_settings.h"
#include "meter_registry_store.h"
#include "ntp_server.h"
#include "settings_bank.h"
#include <cstdio>
#include <cstdlib>
#include <map>
#include <string>
#include <vector>
using namespace fort;
#define check(x) do { if (!(x)) { printf("FAIL nvs guard line %d: %s\n", __LINE__, #x); exit(1); } } while (0)

// As the SDK does: after a failed flash read the page is gone until the next start
// (`dropped`), its keys look absent, and only the statistics still tell.
struct Chip {
    std::map<std::string, std::vector<uint8_t>> keys;
    size_t entries = 504;
    int failAt = -1, failFor = 0, calls = 0, writes = 0;
    bool drops = false, flag = false;
    std::string dropped;
    size_t available() const {
        size_t used = 0;
        for (const auto &key : keys) used += nvsEntries(key.second.size());
        return used < entries ? entries - used : 0;
    }
};
static Chip chip;
struct Model {
    static bool &unread() { return chip.flag; }
    static bool healthy(size_t &available) { available = chip.available(); return chip.dropped.empty(); }
 protected:
    NvsRead open(const char *, bool) { return NvsRead::Value; }
    void close() {}
    NvsRead look(const char *key) {
        const int now = chip.calls++;
        if (chip.dropped == key) return NvsRead::Absent;
        if (now >= chip.failAt && now < chip.failAt + chip.failFor) {
            if (chip.drops) { chip.dropped = key; return NvsRead::Absent; }
            return NvsRead::Unreadable;
        }
        return chip.keys.count(key) ? NvsRead::Value : NvsRead::Absent;
    }
    NvsRead size(const char *key, size_t &size) {
        const NvsRead found = look(key);
        if (found == NvsRead::Value) size = chip.keys[key].size();
        return found;
    }
    NvsRead read(const char *key, void *bytes, size_t size) {
        const NvsRead found = look(key);
        if (found == NvsRead::Value) memcpy(bytes, chip.keys[key].data(), size);
        return found;
    }
    bool write(const char *key, const void *bytes, size_t size) {
        const uint8_t *from = static_cast<const uint8_t *>(bytes);
        ++chip.writes;
        if (chip.available() < nvsEntries(size)) { chip.keys.erase(key); return false; } // what the SDK can do
        chip.keys[key].assign(from, from + size);
        return true;
    }
    bool erase(const char *key) { ++chip.writes; return chip.keys.erase(key) == 1; }
    static void markUnread() { chip.flag = true; }
    static void pause() {}
};
using Store = GuardedNvs<Model>;

// Load with a fault at every read, for one, two and many calls, and with a dropped
// page. Either the newest value is there, or the flag is set. And then no write
// reaches the memory.
template<class Load, class Save>
static void everyRead(Load load, Save save) {
    const auto keys = chip.keys;
    unsigned flagged = 0, healed = 0;
    for (int kind = 0; kind < 4; ++kind) for (int at = 0;; ++at) {
        chip = Chip();
        chip.keys = keys;
        chip.failAt = at;
        chip.failFor = kind == 2 ? 1000 : kind == 3 ? 1 : kind + 1;
        chip.drops = kind == 3;
        Store store;
        const bool newest = load(store);
        const bool reached = chip.calls > at;
        if (!chip.flag) { check(newest); ++healed; }
        else {
            ++flagged;
            chip.failAt = -1; // readable again, but the station already took a default
            chip.writes = 0;
            save(store);
            store.remove("captures");
            check(!chip.writes && chip.keys == keys);
        }
        if (kind < 2) check(!chip.flag); // one or two failed tries are repeated
        if (!reached) break;
    }
    check(flagged && healed);
    chip = Chip();
    chip.keys = keys;
}

static void testReads() {
    { // Settings bank: the newest of two, and never the import of the old record.
        chip = Chip();
        SettingsBank<16> bank;
        uint8_t bytes[16] = {1};
        const auto valid = [](const uint8_t *, size_t) { return true; };
        Store store;
        for (uint8_t i = 1; i < 5; ++i) { bytes[0] = i; check(bank.save(store, "config_a", "config_b", bytes)); }
        everyRead([&](Store &s) { return bank.load(s, "config_a", "config_b", valid) && bank.present && bank.payload()[0] == 4; },
                  [&](Store &s) { check(!bank.save(s, "config_a", "config_b", bytes)); });
    }
    { // Gas or power mode.
        chip = Chip();
        Store store;
        SettingsBank<flow_meter::SETTINGS_BYTES> bank;
        flow_meter::Settings gas, out;
        gas.source = flow_meter::FLOW;
        uint8_t bytes[flow_meter::SETTINGS_BYTES];
        flow_meter::encode(gas, bytes);
        check(bank.save(store, flow_meter::SETTINGS_A, flow_meter::SETTINGS_B, bytes));
        bool degraded = false;
        everyRead([&](Store &s) {
                      out = flow_meter::Settings();
                      return flow_meter::loadSavedMode(s, bank, out, degraded) == flow_meter::SavedMode::Saved &&
                             out.source == flow_meter::FLOW; },
                  [&](Store &s) { check(!bank.save(s, flow_meter::SETTINGS_A, flow_meter::SETTINGS_B, bytes)); });
    }
    { // Saved meters and the counter of their IDs.
        chip = Chip();
        Store store;
        static MeterRegistryStore registry;
        check(registry.load(store, true));
        for (unsigned i = 0; i < 3; ++i) {
            MeterRegistry next = registry.registry;
            next.nextId = uint16_t(5 + i);
            check(registry.commit(store, next));
        }
        const uint16_t id = registry.registry.nextId;
        const uint32_t generation = registry.registry.generation;
        everyRead([&](Store &s) {
                      return registry.load(s, true) && registry.registry.nextId == id && registry.registry.generation == generation; },
                  [&](Store &s) { MeterRegistry next = registry.registry; ++next.nextId; check(!registry.commit(s, next)); });
    }
    { // LoRa settings, choice of the protocol, time server.
        chip = Chip();
        Store store;
        lora::SettingsStore radio;
        lora::Settings settings;
        adaptive::StackStore stack;
        for (unsigned i = 0; i < 3; ++i) { settings.nodeId = uint16_t(10 + i); check(radio.save(store, settings)); }
        check(stack.save(store, stack.settings) && !*ntp_server::save(store, "192.0.2.7"));
        char name[ntp_server::NAME_BYTES + 1];
        everyRead([&](Store &s) {
                      const bool ok = radio.load(s) && radio.settings.nodeId == 12;
                      return stack.load(s) && stack.bank >= 0 && ntp_server::load(s, name) == ntp_server::Load::Set && ok; },
                  [&](Store &s) {
                      check(!radio.save(s, settings) && !stack.save(s, stack.settings) && *ntp_server::save(s, "192.0.2.8")); });
    }
    { // Checkpoints, as readCaptureNVS() of the firmware reads them.
        chip = Chip();
        Store store;
        CaptureDay day;
        day.number = 20800;
        day.revision = 3;
        uint8_t bytes[CAPTURE_RECORD_SIZE], verify[CAPTURE_RECORD_SIZE];
        encodeCaptureDay(day, bytes);
        check(verifiedPut(store, "captures", bytes, verify, sizeof(bytes)));
        everyRead([&](Store &s) {
                      CaptureDay out;
                      const size_t size = s.isKey("captures") ? s.getBytesLength("captures") : 0;
                      return captureRecordSize(size) && s.getBytes("captures", verify, size) == size &&
                             decodeCaptureDay(verify, size, out) && out.revision == 3; },
                  [&](Store &s) { check(!verifiedPut(s, "captures", bytes, verify, sizeof(bytes))); });
    }
    chip = Chip(); // a new board: absent is an answer, and nothing is a fault
    Store store;
    check(!store.isKey("config_a") && !store.getBytesLength("config_a") && !chip.flag);
}
static void testRoom() {
    chip = Chip();
    Store store;
    std::vector<uint8_t> small(446, 1), large(2818, 2);
    check(store.putBytes("captures", small.data(), small.size()) == small.size());
    check(store.putBytes("meters_a", large.data(), large.size()) == large.size());
    for (unsigned i = 0; chip.available() >= 91 + 40; ++i)
        check(store.putBytes(std::to_string(i).c_str(), small.data(), 30) == 30);
    const auto before = chip.keys;
    const int writes = chip.writes;
    // The large record no longer fits: refused, and the one before it stays.
    large[0] = 3;
    check(!store.putBytes("meters_a", large.data(), large.size()) && chip.keys == before && chip.writes == writes);
    small[0] = 9; // a checkpoint still fits
    check(store.putBytes("captures", small.data(), small.size()) == small.size());
    for (unsigned i = 0; chip.available() >= 16; ++i)
        check(store.putBytes(("x" + std::to_string(i)).c_str(), small.data(), 30) == 30);
    small[0] = 10;
    check(!store.putBytes("captures", small.data(), small.size()) && chip.keys["captures"][0] == 9 && !chip.flag);
    check(store.remove("captures") && !store.isKey("captures"));
}
static void testOldKeys() {
    chip = Chip();
    chip.keys = {{"config", {1}}, {"wifi", {1}}, {"source_a", {1}}, {"config_a", {1}}};
    Store store;
    bool sdk = true;
    const auto other = [&](bool erase) { if (erase) sdk = false; return sdk; };
    const auto start = [&](bool wifi) {
        const NvsOldKey keys[] = {{"config", true}, {"wifi", wifi}, {"source_a", true}, {"source_b", true}};
        return removeOldKeys(store, keys, other);
    };
    check(!start(false) && sdk && chip.keys.size() == 5); // the first start only sets the mark
    check(start(false) == 2 && !sdk);
    check(chip.keys.count("wifi") && chip.keys.count("config_a") && chip.keys.size() == 2); // no good bank: kept
    check(!start(true) && start(true) == 1 && chip.keys.size() == 1 && chip.keys.count("config_a"));
    const int writes = chip.writes;
    check(!start(true) && chip.writes == writes); // nothing is written when nothing is left
    chip.keys["config"] = {1};
    check(!start(true));
    chip.flag = true; // unread settings: remove nothing
    check(!start(true) && chip.keys.count("config"));
}
int main() {
    testReads();
    testRoom();
    testOldKeys();
    for (uint32_t i = 0; i < 20; ++i) check(nvsRetryMs(i) >= 10000 && nvsRetryMs(i) <= 640000);
    puts("PASS: a fault at every read of every settings store, no write that does not fit, old keys at the second start");
}
