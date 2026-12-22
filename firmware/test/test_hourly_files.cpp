// SPDX-License-Identifier: GPL-3.0-only
#include "hourly_files.h"
#include "uplink_policy.h"
#include <cassert>
#include <cstdio>
#include <map>
#include <string>
#include <vector>
using namespace fort;
using namespace fort::flow_meter;

// In-memory filesystem. Failures affect only the operation, never the bytes.
struct Disk {
    std::map<std::string, std::vector<uint8_t>> files;
    bool openFails = false, stateFails = false, shortRead = false, writeFails = false, renameFails = false;
    template<class Path> FileState state(const Path &path, size_t &size) {
        if (stateFails) return FileState::Unknown;
        const auto it = files.find(path.c_str());
        if (it == files.end()) return FileState::Absent;
        size = it->second.size();
        return FileState::Present;
    }
    template<class Path> bool exists(const Path &path) {
        size_t size = 0;
        return state(path, size) != FileState::Absent;
    }
    template<class Path> bool read(const Path &path, uint8_t *bytes, size_t size) {
        const auto it = files.find(path.c_str());
        if (openFails || shortRead || it == files.end() || it->second.size() < size) return false;
        std::copy(it->second.begin(), it->second.begin() + size, bytes);
        return true;
    }
    template<class Path> bool write(const Path &path, const uint8_t *bytes, size_t size) {
        if (openFails || writeFails) return false;
        files[path.c_str()].assign(bytes, bytes + size);
        return true;
    }
    template<class Path> bool rename(const Path &from, const Path &to) {
        const auto it = files.find(from.c_str());
        if (renameFails || it == files.end()) return false;
        const std::vector<uint8_t> bytes = it->second;
        files.erase(it);
        files[to.c_str()] = bytes;
        return true;
    }
    template<class Path> bool remove(const Path &path) { return files.erase(path.c_str()) == 1; }
};

static const uint32_t BASE_DAY = 20800;
static uint32_t hourOf(uint32_t day, unsigned slot) { return hourAt(day, slot); }
static HourlyRecord reading(uint32_t hour, double total) {
    HourlyRecord r;
    r.started = r.captured = hour;
    r.sample.total = total;
    return r;
}
static std::string place(uint32_t day) { return HourlyFiles<Disk>::dayPath(day).c_str(); }

int main() {
    { // Ordinary days, and a later day in the same place.
        Disk disk;
        HourlyFiles<Disk> files(disk);
        HourlyDay day;
        for (unsigned h = 0; h < 5; ++h)
            assert(files.save(hourOf(BASE_DAY, h), reading(hourOf(BASE_DAY, h), h)) == HourlySave::Saved);
        assert(files.day(BASE_DAY, day) == HourlyRead::Ready && day.records[4].sample.total == 4);
        assert(files.save(hourOf(BASE_DAY, 4), reading(hourOf(BASE_DAY, 4), 99)) == HourlySave::Saved);
        assert(files.day(BASE_DAY, day) == HourlyRead::Ready && day.records[4].sample.total == 4);
        assert(files.save(hourOf(BASE_DAY, 2) - 86400 * RETENTION_DAYS,
                          reading(hourOf(BASE_DAY, 2) - 86400 * RETENTION_DAYS, 1)) == HourlySave::Refused);
        const uint32_t next = BASE_DAY + RETENTION_DAYS;
        assert(files.save(hourOf(next, 0), reading(hourOf(next, 0), 7)) == HourlySave::Saved);
        assert(files.day(BASE_DAY, day) == HourlyRead::Absent && files.day(next, day) == HourlyRead::Ready);
        assert(disk.files.size() == 1);
    }
    // C22: 100 failures of each kind skip no day, give up no hour, change no byte.
    for (int kind = 0; kind < 3; ++kind) {
        Disk disk;
        HourlyFiles<Disk> files(disk);
        for (unsigned h = 0; h < 5; ++h) files.save(hourOf(BASE_DAY, h), reading(hourOf(BASE_DAY, h), h));
        const auto before = disk.files;
        PendingHours pending;
        pending.push(hourOf(BASE_DAY, 5), reading(hourOf(BASE_DAY, 5), 5));
        iot::UnreadableDays days;
        (kind == 0 ? disk.openFails : kind == 1 ? disk.stateFails : disk.shortRead) = true;
        for (unsigned i = 0; i < 100; ++i) {
            HourlyDay day;
            bool first = false;
            const HourlyRead result = files.day(BASE_DAY, day);
            assert(result == HourlyRead::Busy);
            if (result == HourlyRead::Corrupt) days.skip(BASE_DAY, first);
            assert(pending.result(files.save(pending.hour(), pending.record())));
        }
        assert(!days.count && !pending.lost() && pending.size() == 1 && disk.files == before);
        disk.openFails = disk.stateFails = disk.shortRead = false;
        HourlyDay day;
        assert(pending.result(files.save(pending.hour(), pending.record())) && pending.empty() && !pending.lost());
        assert(files.day(BASE_DAY, day) == HourlyRead::Ready);
        for (unsigned h = 0; h < 6; ++h) assert(day.records[h].sample.total == h);
    }
    { // A staged hour survives failed opens as well.
        Disk disk;
        HourlyFiles<Disk> files(disk);
        files.save(hourOf(BASE_DAY, 0), reading(hourOf(BASE_DAY, 0), 0));
        disk.renameFails = true;
        assert(files.save(hourOf(BASE_DAY, 1), reading(hourOf(BASE_DAY, 1), 1)) == HourlySave::Failed);
        disk.renameFails = false;
        const auto before = disk.files;
        disk.openFails = true;
        for (unsigned i = 0; i < 100; ++i) assert(!files.promote());
        assert(disk.files == before);
        disk.openFails = false;
        assert(files.promote());
        HourlyDay day;
        assert(files.day(BASE_DAY, day) == HourlyRead::Ready && day.records[1].sample.total == 1);
    }
    { // Wrong content is skipped after four scans and stays in place.
        Disk disk;
        HourlyFiles<Disk> files(disk);
        files.save(hourOf(BASE_DAY, 0), reading(hourOf(BASE_DAY, 0), 0));
        disk.files[place(BASE_DAY)][20] ^= 1;
        const auto before = disk.files;
        iot::UnreadableDays days;
        HourlyDay day;
        bool first = false;
        for (unsigned i = 1; i <= iot::UnreadableDays::SCANS; ++i) {
            assert(files.day(BASE_DAY, day) == HourlyRead::Corrupt);
            assert(days.skip(BASE_DAY, first) == (i == iot::UnreadableDays::SCANS));
        }
        assert(first && days.count == 1 && disk.files == before);
        // A truncated file is wrong content too.
        disk.files[place(BASE_DAY)].resize(10);
        assert(files.day(BASE_DAY, day) == HourlyRead::Corrupt);
    }
    { // C27: the LoRa scan reads one day per call, with one damaged day.
        Disk disk;
        HourlyFiles<Disk> files(disk);
        const uint32_t latest = BASE_DAY + 4;
        for (uint32_t d : {BASE_DAY + 1, BASE_DAY + 3})
            files.save(hourOf(d, 0), reading(hourOf(d, 0), d));
        disk.files[place(BASE_DAY + 1)][20] ^= 1;
        const auto before = disk.files;
        iot::UnreadableDays days;
        uint32_t scan = 0;
        const auto step = [&]() { // the selection in selectAdaptiveDurable()
            const uint32_t day = scan ? scan : BASE_DAY;
            HourlyDay out;
            bool first = false;
            scan = 0;
            const HourlyRead result = files.day(day, out);
            if (result == HourlyRead::Ready) return day;
            if (result == HourlyRead::Busy) return 0u;
            if (result == HourlyRead::Corrupt && !days.skip(day, first)) return 0u;
            scan = iot::nextScanDay(day, latest);
            return 0u;
        };
        disk.openFails = true;
        for (unsigned i = 0; i < 100; ++i) assert(!step());
        assert(!days.count);
        disk.openFails = false;
        uint32_t found = 0;
        for (unsigned i = 0; i < 20 && !found; ++i) found = step();
        assert(found == BASE_DAY + 3 && days.count == 1 && days.skipped == BASE_DAY + 1);
        assert(disk.files == before);
        assert(iot::nextScanDay(latest, latest) == 0);
    }
    { // C23: a damaged file in the place of today, whose content is 62 days old.
        Disk disk;
        HourlyFiles<Disk> files(disk);
        const uint32_t today = BASE_DAY + RETENTION_DAYS;
        files.save(hourOf(BASE_DAY, 0), reading(hourOf(BASE_DAY, 0), 0));
        disk.files[place(today)][20] ^= 1;
        const auto damaged = disk.files[place(today)];
        PendingHours pending;
        pending.push(hourOf(today, 3), reading(hourOf(today, 3), 3));
        // Neither a failed open nor a failed rename gives the hour up.
        disk.openFails = true;
        for (unsigned i = 0; i < 100; ++i) assert(pending.result(files.save(pending.hour(), pending.record())));
        disk.openFails = false;
        disk.renameFails = true;
        for (unsigned i = 0; i < 100; ++i) assert(pending.result(files.save(pending.hour(), pending.record())));
        disk.renameFails = false;
        assert(disk.files.size() == 1 && disk.files[place(today)] == damaged && pending.size() == 1);
        assert(files.save(pending.hour(), pending.record()) == HourlySave::Saved);
        HourlyDay day;
        assert(files.day(today, day) == HourlyRead::Ready && day.records[3].sample.total == 3);
        assert(disk.files[place(today) + ".bad"] == damaged && disk.files.size() == 2);
        assert(files.save(hourOf(today, 4), reading(hourOf(today, 4), 4)) == HourlySave::Saved);
        // Further damage takes the next names and never replaces earlier bytes.
        for (unsigned n = 2; n <= 9; ++n) {
            disk.files[place(today)] = {uint8_t(n)};
            assert(files.save(hourOf(today, 4 + n), reading(hourOf(today, 4 + n), n)) == HourlySave::Saved);
            assert(disk.files[place(today) + ".bad" + std::to_string(n)] == std::vector<uint8_t>{uint8_t(n)});
        }
        assert(disk.files[place(today) + ".bad"] == damaged);
        // All nine names taken: the hour is reported as before, nothing is overwritten.
        disk.files[place(today)] = {77};
        const auto before = disk.files;
        assert(files.save(hourOf(today, 20), reading(hourOf(today, 20), 1)) == HourlySave::Unreadable);
        assert(disk.files == before);
    }
    { // A damaged file next to a valid copy: the valid one is used.
        Disk disk;
        HourlyFiles<Disk> files(disk);
        files.save(hourOf(BASE_DAY, 0), reading(hourOf(BASE_DAY, 0), 10));
        disk.files[place(BASE_DAY) + ".bak"] = disk.files[place(BASE_DAY)];
        disk.files[place(BASE_DAY)] = {1, 2, 3};
        assert(files.save(hourOf(BASE_DAY, 1), reading(hourOf(BASE_DAY, 1), 11)) == HourlySave::Saved);
        HourlyDay day;
        assert(files.day(BASE_DAY, day) == HourlyRead::Ready);
        assert(day.records[0].sample.total == 10 && day.records[1].sample.total == 11);
    }
    { // An hour staged before a power cut is finished in a damaged place too.
        Disk disk;
        HourlyFiles<Disk> files(disk);
        disk.renameFails = true;
        assert(files.save(hourOf(BASE_DAY, 1), reading(hourOf(BASE_DAY, 1), 1)) == HourlySave::Failed);
        disk.renameFails = false;
        disk.files[place(BASE_DAY)] = {1, 2, 3};
        assert(files.promote());
        HourlyDay day;
        assert(files.day(BASE_DAY, day) == HourlyRead::Ready && day.records[1].sample.total == 1);
        assert(disk.files[place(BASE_DAY) + ".bad"] == (std::vector<uint8_t>{1, 2, 3}));
    }
    { // The same four results for the power archive.
        Disk disk;
        CaptureDay saved, out;
        saved.number = BASE_DAY;
        uint8_t bytes[CAPTURE_RECORD_SIZE];
        encodeCaptureDay(saved, bytes);
        const std::string path = "/c" + std::to_string(BASE_DAY) + ".bin";
        assert(readCaptureArchive(disk, BASE_DAY, bytes, out) == FileRead::Absent);
        disk.files[path].assign(bytes, bytes + sizeof(bytes));
        assert(readCaptureArchive(disk, BASE_DAY, bytes, out) == FileRead::Valid && out.number == BASE_DAY);
        for (int kind = 0; kind < 3; ++kind) {
            (kind == 0 ? disk.openFails : kind == 1 ? disk.stateFails : disk.shortRead) = true;
            for (unsigned i = 0; i < 100; ++i)
                assert(readCaptureArchive(disk, BASE_DAY, bytes, out) == FileRead::Unreadable);
            disk.openFails = disk.stateFails = disk.shortRead = false;
        }
        disk.files[path][20] ^= 1;
        assert(readCaptureArchive(disk, BASE_DAY, bytes, out) == FileRead::Invalid);
        disk.files[path][20] ^= 1;
        disk.files[path + ".bak"] = {1, 2, 3};
        assert(readCaptureArchive(disk, BASE_DAY, bytes, out) == FileRead::Valid);
    }
    { // C28: a failed read of today's checkpoint file never starts an empty day.
        CaptureDay today, older, out, staged;
        today.number = BASE_DAY;
        today.revision = 4;
        today.points[0].status = CAPTURE_MISSED;
        older.number = BASE_DAY - 1;
        uint8_t bytes[CAPTURE_RECORD_SIZE];
        const auto put = [&](Disk &disk, const std::string &path, const CaptureDay &day) {
            encodeCaptureDay(day, bytes);
            disk.files[path].assign(bytes, bytes + sizeof(bytes));
        };
        const auto pathOf = [](uint32_t day) { return "/c" + std::to_string(day) + ".bin"; };
        for (bool staging : {false, true}) {
            Disk disk;
            put(disk, staging ? "/capture.pending" : pathOf(BASE_DAY), today);
            put(disk, pathOf(BASE_DAY - 1), older);
            const auto before = disk.files;
            for (uint32_t start : {0u, BASE_DAY - 1}) {
                CaptureTracker log;
                if (start) log.newDay(start);
                for (int kind = 0; kind < 3; ++kind) {
                    (kind == 0 ? disk.openFails : kind == 1 ? disk.stateFails : disk.shortRead) = true;
                    for (unsigned i = 0; i < 100; ++i) {
                        const FileRead result = readCaptureCopies(disk, BASE_DAY, bytes, staged, out);
                        assert(!openCaptureDay(log, BASE_DAY, result, out) && log.day.number == start);
                    }
                    disk.openFails = disk.stateFails = disk.shortRead = false;
                }
                const FileRead result = readCaptureCopies(disk, BASE_DAY, bytes, staged, out);
                assert(openCaptureDay(log, BASE_DAY, result, out) && log.day.number == BASE_DAY);
                assert(log.day.revision == 4 && log.day.points[0].status == CAPTURE_MISSED);
            }
            assert(disk.files == before);
        }
        Disk disk;
        CaptureTracker log; // no file, then damaged content: the day starts empty
        FileRead result = readCaptureCopies(disk, BASE_DAY, bytes, staged, out);
        assert(openCaptureDay(log, BASE_DAY, result, out) && log.day.number == BASE_DAY && !log.day.revision);
        disk.files[pathOf(BASE_DAY)] = {1, 2, 3};
        log.newDay(BASE_DAY - 1);
        result = readCaptureCopies(disk, BASE_DAY, bytes, staged, out);
        assert(openCaptureDay(log, BASE_DAY, result, out) && log.day.number == BASE_DAY && !log.day.revision);
        // An older copy of the same day takes the fuller file, never a conflicting one.
        assert(openCaptureDay(log, BASE_DAY, FileRead::Valid, today) && log.day.revision == 4);
        CaptureDay conflict = today;
        conflict.revision = 9;
        conflict.points[0].status = CAPTURE_WAITING;
        assert(openCaptureDay(log, BASE_DAY, FileRead::Valid, conflict) && log.day.revision == 4);
        // Boot: the newest day is unreadable, so the older one must not win.
        put(disk, pathOf(BASE_DAY), today);
        put(disk, pathOf(BASE_DAY - 1), older);
        const uint32_t days[] = {BASE_DAY, BASE_DAY - 1};
        uint32_t day = 0;
        bool newestFails = true;
        const auto read = [&](uint32_t number, CaptureDay &found) {
            disk.openFails = newestFails && number == BASE_DAY;
            return readCaptureArchive(disk, number, bytes, found);
        };
        assert(latestCaptureDay(days, 2, read, out, day) == FileRead::Unreadable && day == BASE_DAY);
        newestFails = false;
        assert(latestCaptureDay(days, 2, read, out, day) == FileRead::Valid && out.number == BASE_DAY);
        disk.files[pathOf(BASE_DAY)] = {1, 2, 3};
        assert(latestCaptureDay(days, 2, read, out, day) == FileRead::Valid && out.number == BASE_DAY - 1);
    }
    { // A failed open during the promotion moves no good file aside.
        struct Late : Disk {
            unsigned reads = 0;
            bool read(const FilePath &path, uint8_t *bytes, size_t size) {
                return ++reads != 4 && Disk::read(path, bytes, size);
            }
        } disk;
        const auto accept = [&](const FilePath &path) {
            uint8_t byte;
            return readArchiveFile(disk, path, &byte, [](size_t n) { return n == 1; },
                                   [](const uint8_t *b, size_t) { return *b == 1; });
        };
        disk.files["/t"] = {1};
        disk.files["/p"] = {1};
        disk.files["/b"] = {1};
        disk.reads = 2; // the second validation, the canonical file, fails to open
        assert(!installVerifiedArchive(disk, FilePath("/t"), FilePath("/p"), FilePath("/b"), accept));
        assert(disk.files.size() == 3 && disk.files.count("/p"));
        disk.files["/p"] = {9};
        assert(installVerifiedArchive(disk, FilePath("/t"), FilePath("/p"), FilePath("/b"), accept));
        assert(disk.files["/p.bad"] == std::vector<uint8_t>{9} && disk.files["/p"] == std::vector<uint8_t>{1});
    }
    puts("hourly files: ok");
}
