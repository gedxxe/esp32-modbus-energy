// SPDX-License-Identifier: GPL-3.0-only
// Start-up meter mode: saved settings against the compiled card profile.
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <map>
#include <string>
#include <vector>
#include "meter_mode.h"

#define CHECK(x) do { if (!(x)) { std::fprintf(stderr, "FAIL line %d: %s\n", __LINE__, #x); std::exit(1); } } while (0)

using namespace fort;
using namespace fort::flow_meter;

namespace {
struct Disk {
    std::map<std::string, std::vector<uint8_t>> values;
    bool isKey(const char *key) { return values.count(key) != 0; }
    size_t getBytesLength(const char *key) { return values[key].size(); }
    size_t getBytes(const char *key, void *out, size_t n) {
        auto &v = values[key];
        if (v.size() < n) return 0;
        memcpy(out, v.data(), n);
        return n;
    }
    size_t putBytes(const char *key, const void *bytes, size_t n) {
        auto p = static_cast<const uint8_t *>(bytes);
        values[key] = std::vector<uint8_t>(p, p + n);
        return n;
    }
};

void saveCurrent(Disk &disk, const Settings &s) {
    SettingsBank<SETTINGS_BYTES> bank;
    uint8_t bytes[SETTINGS_BYTES];
    encode(s, bytes);
    CHECK(bank.load(disk, SETTINGS_A, SETTINGS_B, [](const uint8_t *, size_t) { return true; }));
    CHECK(bank.save(disk, SETTINGS_A, SETTINGS_B, bytes));
}

ModeChoice boot(Disk &disk, const char *card, SavedMode *seen = nullptr) {
    SettingsBank<SETTINGS_BYTES> bank;
    Settings stored;
    bool legacyDegraded = false;
    const SavedMode saved = loadSavedMode(disk, bank, stored, legacyDegraded);
    if (seen) *seen = saved;
    return chooseMode(saved, stored, cardMode(card));
}

bool defaultsFor(const Settings &s, Source source) {
    Settings expected;
    expected.source = source;
    return equal(s, expected);
}
} // namespace

int main() {
    CHECK(cardMode(nullptr) == CardMode::None && cardMode("") == CardMode::None);
    CHECK(cardMode("gas-turbine") == CardMode::Gas && cardMode("fort") == CardMode::Power);
    CHECK(cardMode("schneider-pm5100-dr") == CardMode::Power);

    // No saved mode plus a gas card: gas mode, slave 1, 9600 baud, nothing written.
    {
        Disk disk;
        SavedMode saved;
        const ModeChoice c = boot(disk, "gas-turbine", &saved);
        CHECK(saved == SavedMode::None);
        CHECK(c.ready && c.fromCard && !c.mismatch && c.settings.source == FLOW);
        CHECK(c.settings.slave == 1 && c.settings.baud == 9600 && defaultsFor(c.settings, FLOW));
        CHECK(disk.values.empty());
    }
    // No saved mode plus a power card: power default as before.
    {
        Disk disk;
        const ModeChoice c = boot(disk, "fort");
        CHECK(c.ready && !c.fromCard && !c.mismatch && defaultsFor(c.settings, POWER));
    }
    // No saved mode and no card (LoRa-only or unprovisioned build): power default.
    {
        Disk disk;
        const ModeChoice c = boot(disk, nullptr);
        CHECK(c.ready && !c.fromCard && !c.mismatch && defaultsFor(c.settings, POWER));
    }
    // A saved mode wins, also against the card, and reports the mismatch.
    {
        Disk disk;
        Settings power;
        saveCurrent(disk, power);
        ModeChoice c = boot(disk, "gas-turbine");
        CHECK(c.ready && !c.fromCard && c.mismatch && c.settings.source == POWER);

        Disk gasDisk;
        Settings gas;
        gas.source = FLOW;
        gas.slave = 7;
        gas.baud = 4800;
        saveCurrent(gasDisk, gas);
        c = boot(gasDisk, "fort");
        CHECK(c.ready && c.mismatch && equal(c.settings, gas));
        c = boot(gasDisk, "gas-turbine");
        CHECK(c.ready && !c.mismatch && equal(c.settings, gas));
        c = boot(gasDisk, nullptr);
        CHECK(c.ready && !c.mismatch && equal(c.settings, gas));
        c = boot(disk, "fort");
        CHECK(c.ready && !c.mismatch && c.settings.source == POWER);
    }
    // Damaged saved settings never count as "no saved mode", whatever the card says.
    {
        Disk disk;
        Settings power;
        saveCurrent(disk, power);
        power.gaugeMax = 60;
        saveCurrent(disk, power); // second generation goes to the other copy
        CHECK(disk.values.count(SETTINGS_A) && disk.values.count(SETTINGS_B));
        disk.values[SETTINGS_B][3] ^= 1;
        SavedMode saved;
        ModeChoice c = boot(disk, "gas-turbine", &saved);
        CHECK(saved == SavedMode::Saved); // the second copy is still readable
        CHECK(c.ready && c.mismatch && c.settings.source == POWER);
        disk.values[SETTINGS_A][3] ^= 1;
        c = boot(disk, "gas-turbine", &saved);
        CHECK(saved == SavedMode::Damaged && !c.ready && !c.fromCard);
        c = boot(disk, nullptr, &saved);
        CHECK(saved == SavedMode::Damaged && !c.ready);
    }
    // A current bank of the wrong length is damaged, not absent.
    {
        Disk disk;
        disk.values[SETTINGS_A] = std::vector<uint8_t>(5, 0);
        SavedMode saved;
        const ModeChoice c = boot(disk, "gas-turbine", &saved);
        CHECK(saved == SavedMode::Damaged && !c.ready);
    }
    // The older source_a/source_b key is a saved mode.
    {
        Disk disk;
        SettingsBank<SETTINGS_V1_BYTES> legacy;
        const uint8_t old[] = {1, POWER, 50, 0, 0, 0};
        CHECK(legacy.save(disk, LEGACY_SETTINGS_A, LEGACY_SETTINGS_B, old));
        SavedMode saved;
        ModeChoice c = boot(disk, "gas-turbine", &saved);
        CHECK(saved == SavedMode::Saved && c.ready && !c.fromCard && c.mismatch);
        CHECK(c.settings.source == POWER && c.settings.gaugeMax == 50);

        Disk gasDisk;
        const uint8_t oldGas[] = {1, FLOW, 125, 0, 0, 0};
        CHECK(legacy.save(gasDisk, LEGACY_SETTINGS_A, LEGACY_SETTINGS_B, oldGas));
        c = boot(gasDisk, "gas-turbine", &saved);
        CHECK(saved == SavedMode::Saved && !c.mismatch && c.settings.source == FLOW && c.settings.gaugeMax == 125);

        // The older copy damaged: damaged, not absent.
        for (const char *key : {LEGACY_SETTINGS_A, LEGACY_SETTINGS_B})
            if (gasDisk.values.count(key)) gasDisk.values[key][3] ^= 1;
        c = boot(gasDisk, "gas-turbine", &saved);
        CHECK(saved == SavedMode::Damaged && !c.ready);
    }
    // loadSettings keeps its old answer for every case above.
    {
        Disk empty;
        SettingsBank<SETTINGS_BYTES> bank;
        Settings out;
        bool degraded = false;
        CHECK(loadSettings(empty, bank, out, degraded) && out.source == POWER);
        Disk broken;
        broken.values[SETTINGS_A] = std::vector<uint8_t>(5, 0);
        CHECK(!loadSettings(broken, bank, out, degraded));
    }
    std::puts("PASS: start-up meter mode: card chooses only without a saved mode, saved mode wins and reports a mismatch, damaged settings stop reading, older key counts as saved");
    return 0;
}
