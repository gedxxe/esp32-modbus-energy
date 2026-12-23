// SPDX-License-Identifier: GPL-3.0-only
// The position of the HTTPS upload: which card gets which stored record.
#include "iot_contract.h"
#include "uplink_cursor.h"
#include <assert.h>
#include <map>
#include <set>
#include <stdio.h>
#include <string>
#include <vector>
using namespace fort;
using namespace fort::iot;

struct Flash {
    std::map<std::string, std::vector<uint8_t>> files;
    std::map<std::string, int> errors;
    uint32_t now = 0;
    FaultLog faults;
    FileState state(const FilePath &path, size_t &size) {
        const auto file = files.find(path.text);
        if (file == files.end()) return FileState::Absent;
        size = file->second.size();
        return FileState::Present;
    }
    ReadResult read(const FilePath &path, uint8_t *bytes, size_t size) {
        if (errors.count(path.text)) return readResult(-1, size, errors[path.text]);
        memcpy(bytes, files[path.text].data(), size);
        return ReadResult::Done;
    }
    bool faultConfirmed(const FilePath &path) { return faults.confirmed(path.text, now); }
    void faultCleared(const FilePath &path) { faults.clear(path.text); }
};
const char *const PATHS[2] = {"/ack_a", "/ack_b"};
constexpr uint32_t FIRST_DAY = 20800;
constexpr unsigned DAYS = 6, SLOTS = CAPTURE_COUNT, RECORDS = DAYS * SLOTS;

uint32_t registration(const char *device, const char *meter, const char *profile) {
    Binding b;
    snprintf(b.device, sizeof(b.device), "%s", device);
    snprintf(b.meter, sizeof(b.meter), "%s", meter);
    snprintf(b.profile, sizeof(b.profile), "%s", profile);
    return bindingFingerprint(b);
}
struct Station {
    Flash &flash;
    uint32_t card;
    Cursor ack;
    CursorOrigin origin = CursorOrigin::Busy;
    Station(Flash &f, uint32_t c) : flash(f), card(c) {}
    // The worker asks every two seconds until the answer is not Busy.
    uint32_t start() {
        const uint32_t from = flash.now;
        while ((origin = findCursor(flash, PATHS, SLOTS, card, ack)) == CursorOrigin::Busy) {
            flash.now += 2000;
            assert(flash.now - from < 300000);
        }
        return flash.now - from;
    }
    // Sends the oldest records after the position and stores each receipt.
    void send(unsigned count, std::multimap<unsigned, uint32_t> &website, const std::vector<CaptureDay> *stored = nullptr,
              const char *profile = nullptr) {
        for (unsigned n = 0; n < RECORDS && count; ++n) {
            const uint32_t day = FIRST_DAY + n / SLOTS;
            const uint8_t slot = uint8_t(n % SLOTS);
            if (!later(day, slot, ack.day, ack.index)) continue;
            if (stored && checkpointUpload((*stored)[n / SLOTS], slot, profile) != CheckpointUpload::Ready) continue;
            website.insert({n, card});
            const Cursor next = nextCursor(ack, day, slot, card);
            uint8_t bytes[CURSOR_SIZE];
            cursorBytes(next, bytes);
            const FilePath path(PATHS[next.bank]);
            flash.files[path.text].assign(bytes, bytes + CURSOR_SIZE);
            flash.errors.erase(path.text);
            flash.faults.clear(path.text);
            ack = next;
            --count;
        }
    }
};
// Every record reaches the website; none reaches two cards.
void complete(const std::multimap<unsigned, uint32_t> &website, bool once) {
    for (unsigned n = 0; n < RECORDS; ++n) {
        const auto range = website.equal_range(n);
        std::set<uint32_t> cards;
        for (auto i = range.first; i != range.second; ++i) cards.insert(i->second);
        assert(cards.size() == 1);
        if (once) assert(website.count(n) == 1);
    }
}
const uint32_t OLD = registration("node-01", "meter-01", "profile-a");

void newRegistration() {
    const struct { const char *device, *meter, *profile; CursorOrigin origin; } cases[] = {
        {"node-01", "meter-01", "profile-a", CursorOrigin::Own},
        {"node-02", "meter-01", "profile-a", CursorOrigin::OtherRegistration},
        {"node-01", "meter-02", "profile-a", CursorOrigin::OtherRegistration},
    };
    for (const auto &c : cases) for (unsigned before = 1; before <= RECORDS; ++before) {
        Flash flash;
        std::multimap<unsigned, uint32_t> website;
        Station old(flash, OLD);
        old.start();
        assert(old.origin == CursorOrigin::Fresh);
        old.send(before, website);
        Station next(flash, registration(c.device, c.meter, c.profile));
        assert(next.start() == 0 && next.origin == c.origin);
        assert(next.ack.day == old.ack.day && next.ack.index == old.ack.index && next.ack.sequence == before);
        // Restarts before and after the first record under the new card.
        next.send(1, website);
        Station again(flash, next.card);
        again.start();
        assert(again.origin == (before < RECORDS ? CursorOrigin::Own : c.origin));
        again.send(RECORDS, website);
        complete(website, true);
    }
}
// Records carry the profile they were measured with, and a card takes only its
// own. Those of the old profile that were still waiting cannot go to the new card.
void newProfile() {
    const char *const before = profiles::get(profiles::SCHNEIDER_PM5100).key;
    const char *const after = profiles::get(profiles::SCHNEIDER_PM5100_DR).key;
    for (unsigned changed = 1; changed < RECORDS; changed += 3) for (unsigned sent = 1; sent <= changed; ++sent) {
        std::vector<CaptureDay> stored(DAYS);
        for (unsigned n = 0; n < RECORDS; ++n) {
            CaptureDay &day = stored[n / SLOTS];
            day.number = FIRST_DAY + n / SLOTS;
            MeterCapture &p = day.points[n % SLOTS];
            p.status = CAPTURE_RECORDED;
            p.startedUTC = p.capturedUTC = captureTarget(day.number, n % SLOTS);
            p.energy = 1000 + n;
            p.source.baud = 9600; p.source.parity = 'N'; p.source.slave = 1;
            p.source.ptNum = p.source.ptDen = p.source.ct = 1;
            p.source.profile = n < changed ? profiles::SCHNEIDER_PM5100 : profiles::SCHNEIDER_PM5100_DR;
        }
        Flash flash;
        std::multimap<unsigned, uint32_t> website;
        Station old(flash, registration("node-01", "meter-01", before));
        old.start();
        old.send(sent, website, &stored, before);
        Station next(flash, registration("node-02", "meter-01", after));
        assert(!next.start() && next.origin == CursorOrigin::OtherRegistration && next.ack.sequence == sent);
        next.send(RECORDS, website, &stored, after);
        for (unsigned n = 0; n < RECORDS; ++n) {
            assert(website.count(n) == (n < sent || n >= changed ? 1u : 0u));
            if (website.count(n)) assert(website.find(n)->second == (n < sent ? old.card : next.card));
        }
    }
}
void write(Flash &flash, unsigned bank, uint32_t sequence, uint32_t card, uint32_t day, uint8_t slot) {
    Cursor c;
    c.sequence = sequence; c.registration = card; c.day = day; c.index = slot;
    uint8_t bytes[CURSOR_SIZE];
    cursorBytes(c, bytes);
    flash.files[PATHS[bank]].assign(bytes, bytes + CURSOR_SIZE);
}
void mixedBanks() {
    // The newer file wins, whichever registration wrote it and wherever it is.
    const uint32_t now = registration("node-02", "meter-01", "profile-a");
    for (unsigned bank = 0; bank < 2; ++bank) for (bool newest : {false, true}) {
        Flash flash;
        write(flash, bank, 9, newest ? now : OLD, FIRST_DAY + 2, 3);
        write(flash, 1 - bank, 8, newest ? OLD : now, FIRST_DAY + 2, 2);
        Station station(flash, now);
        station.start();
        assert(station.origin == (newest ? CursorOrigin::Own : CursorOrigin::OtherRegistration));
        assert(station.ack.sequence == 9 && station.ack.bank == bank && station.ack.index == 3);
        // The next save replaces the older file and carries the new registration.
        std::multimap<unsigned, uint32_t> website;
        station.send(1, website);
        assert(website.size() == 1 && website.begin()->first == 2 * SLOTS + 4);
        Cursor saved;
        assert(decodeCursor(flash.files[PATHS[1 - bank]].data(), SLOTS, saved));
        assert(saved.sequence == 10 && saved.registration == now);
    }
}
void damagedAndFaultyBanks() {
    enum Harm { DAMAGED, EMPTY, FAULTY };
    for (uint32_t card : {OLD, registration("node-02", "meter-01", "profile-a")})
        for (Harm harm : {DAMAGED, EMPTY, FAULTY}) for (unsigned harmed : {1u, 2u, 3u}) {
            Flash flash;
            std::multimap<unsigned, uint32_t> website;
            Station old(flash, OLD);
            old.start();
            old.send(12, website); // file A holds record 12, file B record 11
            for (unsigned bank = 0; bank < 2; ++bank) if (harmed & (1u << bank)) {
                if (harm == DAMAGED) flash.files[PATHS[bank]][7] ^= 1;
                if (harm == EMPTY) flash.files[PATHS[bank]].clear();
                if (harm == FAULTY) flash.errors[PATHS[bank]] = EIO;
            }
            Station next(flash, card);
            const uint32_t waited = next.start();
            assert(harm == FAULTY ? waited >= 60000 && waited <= 130000 : !waited);
            const CursorOrigin usable = card == OLD ? CursorOrigin::Own : CursorOrigin::OtherRegistration;
            assert(next.origin == (harmed == 3 ? CursorOrigin::Lost : usable));
            // Without a position the oldest retained record comes first.
            if (harmed == 3) assert(!next.ack.day && next.ack.index == 255 && !next.ack.sequence);
            else assert(next.ack.sequence == (harmed == 1 ? 11u : 12u));
            next.send(RECORDS, website);
            for (unsigned n = 0; n < RECORDS; ++n) assert(website.count(n)); // none lost
            if (card == OLD) complete(website, harmed == 2);                // repeated only on its own card
            if (card != OLD && harmed == 2) complete(website, true);
            Station again(flash, card);
            assert(!again.start() && again.origin == CursorOrigin::Own);
        }
}
void passingErrorsNeverEnd() {
    for (int error : {ENOMEM, EINVAL}) {
        Flash flash;
        write(flash, 0, 4, OLD, FIRST_DAY, 1);
        flash.errors[PATHS[0]] = error;
        Cursor c;
        for (int i = 0; i < 1000; ++i, flash.now += 2000)
            assert(findCursor(flash, PATHS, SLOTS, OLD, c) == CursorOrigin::Busy);
        flash.errors.clear();
        assert(findCursor(flash, PATHS, SLOTS, OLD, c) == CursorOrigin::Own && c.sequence == 4);
    }
}
void storedBytes() {
    // The file format of stations in the field.
    Cursor c;
    c.day = 0x00005140; c.sequence = 0x01020304; c.registration = 0xa1b2c3d4; c.index = 7;
    uint8_t bytes[CURSOR_SIZE];
    cursorBytes(c, bytes);
    const uint8_t expected[18] = {'I', 'A', 'C', 'K', 1, 7, 0x40, 0x51, 0, 0, 4, 3, 2, 1, 0xd4, 0xc3, 0xb2, 0xa1};
    assert(!memcmp(bytes, expected, sizeof(expected)));
    assert(crc16(bytes, 18) == (bytes[18] | bytes[19] << 8));
    Cursor back;
    assert(decodeCursor(bytes, SLOTS, back) && back.registration == c.registration);
    assert(!decodeCursor(bytes, 7, back)); // a slot that this kind of meter does not have
    c.sequence = UINT32_MAX;
    assert(nextCursor(c, c.day, 8, OLD).sequence == 1);
}
// C37: a clock two days ahead, which an operator sets every hour. Readings go
// out again whatever the position files hold, unless one cannot be read yet.
void clockRepairAfterLostPosition() {
    for (int files = 0; files < 4; ++files) { // bit 0 and 1: the first and second file are damaged
        for (bool blocked : {false, true}) {
            Flash flash;
            write(flash, 0, 4, OLD, FIRST_DAY, 1);
            write(flash, 1, 5, OLD, FIRST_DAY, 2);
            for (int bank = 0; bank < 2; ++bank) if (files >> bank & 1) flash.files[PATHS[bank]][6] ^= 1;
            if (blocked) flash.errors[PATHS[0]] = ENOMEM;
            Cursor c;
            const CursorOrigin origin = findCursor(flash, PATHS, SLOTS, OLD, c);
            assert(origin == (blocked ? CursorOrigin::Busy : files == 3 ? CursorOrigin::Lost : CursorOrigin::Own));
            int skew = -2 * 86400;
            unsigned hour = 0;
            for (; hour < 24 * 365 && !readingClockSafe(true, true, skew); ++hour)
                if (rtcRepairAckSafe(true, settled(origin))) skew = 0;
            assert(blocked ? hour == 24 * 365 : hour == 1);
            if (files == 3 && !blocked) assert(!c.day); // no record counts as sent
        }
    }
}
// C35: the first record that LoRa offers, for one position of each path.
void loraStartsAfterHttps() {
    for (bool gas : {false, true}) {
        const unsigned slots = gas ? 24 : fort::CAPTURE_COUNT;
        const unsigned days = 5, total = days * slots;
        const auto at = [&](int record, bool ofGas) {
            Position p;
            p.gas = ofGas;
            if (record < 0) return p; // unknown
            p.known = true;
            p.day = FIRST_DAY + unsigned(record) / slots;
            p.index = uint8_t(unsigned(record) % slots);
            return p;
        };
        const auto first = [&](const Position &lora, const Position &https) {
            const Position from = loraStart(lora, https);
            unsigned n = 0;
            while (n < total && from.known && !later(FIRST_DAY + n / slots, n % slots, from.day, from.index)) ++n;
            return n;
        };
        for (int lora = -1; lora < int(total); ++lora) {
            for (int https = -1; https < int(total); ++https) {
                // Ahead, behind, equal and unknown. No record after both positions is left out.
                const int last = https > lora ? https : lora;
                assert(first(at(lora, gas), at(https, gas)) == unsigned(last + 1));
                // The position of the other kind of record says nothing.
                assert(first(at(lora, gas), at(https, !gas)) == unsigned(lora + 1));
            }
            // HTTPS has read its files and found no position.
            Position none;
            none.known = true;
            none.gas = gas;
            none.index = 255;
            const Position from = loraStart(at(lora, gas), none);
            assert(from.known == (lora >= 0) && first(at(lora, gas), none) == unsigned(lora + 1));
            // A position that was not verified is not used, whatever it holds.
            Position unverified = at(int(total) - 1, gas);
            unverified.known = false;
            assert(first(at(lora, gas), unverified) == unsigned(lora + 1));
        }
    }
}
// A LoRa turn after a clock that was ahead. Hours 0 to 3 are right, hour 9 has the
// time of the wrong clock. Hours before it are stored by hand here, which the
// station does not do after a correction. The scan is the one of main.cpp, one day at a time.
void loraWaitsForTheClock() {
    for (uint32_t ahead : {0u, 1u}) { // the same day, or the next one
        std::map<uint32_t, std::map<unsigned, uint32_t>> captured;
        const auto store = [&](uint32_t day, unsigned hour) { captured[day][hour] = day * 86400 + hour * 3600 + 2; };
        for (unsigned hour = 0; hour < 4; ++hour) store(FIRST_DAY, hour);
        store(FIRST_DAY + ahead, 9);
        Position position;
        std::vector<uint32_t> sent;
        const uint32_t start = FIRST_DAY * 86400 + 4 * 3600 - 600, end = (FIRST_DAY + ahead) * 86400 + 12 * 3600;
        for (uint32_t utc = start; utc < end; utc += 60) {
            const uint32_t today = utc / 86400;
            const unsigned hour = utc % 86400 / 3600;
            if (utc > start + 600 && !captured[today].count(hour)) store(today, hour);
            for (uint32_t day = position.known ? position.day : FIRST_DAY; day <= today; ++day) {
                LoraPick pick = LoraPick::Next;
                for (unsigned i = 0; i < 24 && pick == LoraPick::Next; ++i) {
                    const auto found = captured[day].find(i);
                    pick = loraPick(position, day, uint8_t(i), found == captured[day].end() ? 0 : found->second, utc);
                    if (pick != LoraPick::Offer) continue;
                    assert(found->second <= utc);
                    sent.push_back(found->second);
                    position.known = true; // the Gateway accepts it
                    position.day = day;
                    position.index = uint8_t(i);
                }
                if (pick != LoraPick::Next) break;
            }
        }
        // Every hour went out once and in order, also those before the hour from the future.
        size_t stored = 0;
        for (const auto &day : captured) stored += day.second.size();
        assert(sent.size() == stored && stored == ahead * 24 + 12);
        for (size_t i = 1; i < sent.size(); ++i) assert(sent[i - 1] < sent[i]);
    }
    // Without a clock nothing can be called future. The caller decides then.
    assert(loraPick(Position(), FIRST_DAY, 0, 5, 0) == LoraPick::Offer);
}
int main() {
    newRegistration();
    newProfile();
    mixedBanks();
    damagedAndFaultyBanks();
    passingErrorsNeverEnd();
    storedBytes();
    clockRepairAfterLostPosition();
    loraStartsAfterHttps();
    loraWaitsForTheClock();
    puts("Upload position tests passed");
}
