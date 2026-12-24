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
    bool openFails = false, stateFails = false, shortRead = false, writeFails = false, shortWrite = false, renameFails = false, removeFails = false;
    std::map<std::string, int> errors; // errno of every read of this file
    std::map<std::string, int> stateErrors;
    std::map<std::string, int> wrongReads; // the next reads of this file return one wrong byte
    FaultLog faults;
    uint32_t now = 0;
    bool faultConfirmed(const FilePath &path) { return faults.confirmed(path.c_str(), now); }
    void faultCleared(const FilePath &path) { faults.clear(path.c_str()); }
    template<class Path> FileState state(const Path &path, size_t &size) {
        if (stateFails) return FileState::Unknown;
        if (stateErrors.count(path.c_str())) return FileState::Fault;
        const auto it = files.find(path.c_str());
        if (it == files.end()) return FileState::Absent;
        size = it->second.size();
        return FileState::Present;
    }
    template<class Path> bool exists(const Path &path) {
        size_t size = 0;
        return state(path, size) != FileState::Absent;
    }
    template<class Path> ReadResult read(const Path &path, uint8_t *bytes, size_t size) {
        const auto it = files.find(path.c_str());
        const auto error = errors.find(path.c_str());
        if (error != errors.end()) return readResult(-1, size, error->second);
        if (openFails || it == files.end()) return readResult(-1, size, ENOMEM);
        if (shortRead || it->second.size() < size) return readResult(long(size) - 1, size, 0);
        std::copy(it->second.begin(), it->second.begin() + size, bytes);
        if (wrongReads[path.c_str()] > 0) --wrongReads[path.c_str()], bytes[size / 2] ^= 1;
        return readResult(long(size), size, 0);
    }
    template<class Path> bool write(const Path &path, const uint8_t *bytes, size_t size) {
        if (openFails || writeFails) return false;
        files[path.c_str()].assign(bytes, bytes + (shortWrite ? size / 2 : size));
        return !shortWrite;
    }
    template<class Path> bool rename(const Path &from, const Path &to) {
        const auto it = files.find(from.c_str());
        if (renameFails || it == files.end()) return false;
        const std::vector<uint8_t> bytes = it->second;
        files.erase(it);
        files[to.c_str()] = bytes;
        const auto error = errors.find(from.c_str());
        if (error != errors.end()) { // a flash fault belongs to the bytes, not to the name
            errors[to.c_str()] = error->second;
            errors.erase(from.c_str());
        }
        faults.clear(from.c_str());
        faults.clear(to.c_str());
        return true;
    }
    template<class Path> bool remove(const Path &path) { return !removeFails && files.erase(path.c_str()) == 1; }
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
        assert(files.day(BASE_DAY, day) == FileRead::Valid && day.records[4].sample.total == 4);
        assert(files.save(hourOf(BASE_DAY, 4), reading(hourOf(BASE_DAY, 4), 99)) == HourlySave::Saved);
        assert(files.day(BASE_DAY, day) == FileRead::Valid && day.records[4].sample.total == 4);
        assert(files.save(hourOf(BASE_DAY, 2) - 86400 * RETENTION_DAYS,
                          reading(hourOf(BASE_DAY, 2) - 86400 * RETENTION_DAYS, 1)) == HourlySave::Refused);
        const uint32_t next = BASE_DAY + RETENTION_DAYS;
        assert(files.save(hourOf(next, 0), reading(hourOf(next, 0), 7)) == HourlySave::Saved);
        assert(files.day(BASE_DAY, day) == FileRead::Absent && files.day(next, day) == FileRead::Valid);
        assert(disk.files.size() == 1);
    }
    // C22: 100 failures of each kind skip no day, give up no hour, change no byte.
    // The clock stands still, so a short read is not yet a confirmed flash fault.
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
            const FileRead result = files.day(BASE_DAY, day);
            assert(result == FileRead::Unreadable);
            if (result == FileRead::Invalid) days.skip(BASE_DAY, first);
            assert(pending.result(files.save(pending.hour(), pending.record())));
        }
        assert(!days.count && !pending.lost() && pending.size() == 1 && disk.files == before);
        disk.openFails = disk.stateFails = disk.shortRead = false;
        HourlyDay day;
        assert(pending.result(files.save(pending.hour(), pending.record())) && pending.empty() && !pending.lost());
        assert(files.day(BASE_DAY, day) == FileRead::Valid);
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
        assert(files.day(BASE_DAY, day) == FileRead::Valid && day.records[1].sample.total == 1);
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
            assert(files.day(BASE_DAY, day) == FileRead::Invalid);
            assert(days.skip(BASE_DAY, first) == (i == iot::UnreadableDays::SCANS));
        }
        assert(first && days.count == 1 && disk.files == before);
        // A truncated file is wrong content too.
        disk.files[place(BASE_DAY)].resize(10);
        assert(files.day(BASE_DAY, day) == FileRead::Invalid);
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
            const iot::DayStep next = iot::dayStep(files.day(day, out), day, days, first);
            if (next == iot::DayStep::Use) return day;
            if (next == iot::DayStep::Next) scan = iot::nextScanDay(day, latest);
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
        assert(files.day(today, day) == FileRead::Valid && day.records[3].sample.total == 3);
        assert(disk.files[place(today) + ".bad"] == damaged && disk.files.size() == 2);
        assert(files.save(hourOf(today, 4), reading(hourOf(today, 4), 4)) == HourlySave::Saved);
        // Further damage takes the next names.
        for (unsigned n = 2; n <= 9; ++n) {
            disk.files[place(today)] = {uint8_t(n)};
            assert(files.save(hourOf(today, 4 + n), reading(hourOf(today, 4 + n), n)) == HourlySave::Saved);
            assert(disk.files[place(today) + ".bad" + std::to_string(n)] == std::vector<uint8_t>{uint8_t(n)});
        }
        assert(disk.files[place(today) + ".bad"] == damaged);
        // All nine names taken: the hour is stored, the first eight files stay, .bad9 is the newest.
        disk.files[place(today)] = {77};
        assert(files.save(hourOf(today, 20), reading(hourOf(today, 20), 1)) == HourlySave::Saved);
        assert(disk.files[place(today) + ".bad"] == damaged && disk.files.size() == 10);
        for (unsigned n = 2; n <= 8; ++n) assert(disk.files[place(today) + ".bad" + std::to_string(n)] == std::vector<uint8_t>{uint8_t(n)});
        assert(disk.files[place(today) + ".bad9"] == std::vector<uint8_t>{77});
    }
    { // A damaged file next to a valid copy: the valid one is used.
        Disk disk;
        HourlyFiles<Disk> files(disk);
        files.save(hourOf(BASE_DAY, 0), reading(hourOf(BASE_DAY, 0), 10));
        disk.files[place(BASE_DAY) + ".bak"] = disk.files[place(BASE_DAY)];
        disk.files[place(BASE_DAY)] = {1, 2, 3};
        assert(files.save(hourOf(BASE_DAY, 1), reading(hourOf(BASE_DAY, 1), 11)) == HourlySave::Saved);
        HourlyDay day;
        assert(files.day(BASE_DAY, day) == FileRead::Valid);
        assert(day.records[0].sample.total == 10 && day.records[1].sample.total == 11);
    }
    // C29: a damaged file next to a valid backup, with and without older .bad files.
    for (unsigned older = 0; older <= 9; ++older) {
        Disk disk;
        HourlyFiles<Disk> files(disk);
        files.save(hourOf(BASE_DAY, 0), reading(hourOf(BASE_DAY, 0), 0));
        const std::string path = place(BASE_DAY);
        disk.files[path + ".bak"] = disk.files[path];
        disk.files[path][20] ^= 1;
        const auto damaged = disk.files[path];
        const auto name = [&](unsigned n) { return path + ".bad" + (n > 1 ? std::to_string(n) : ""); };
        for (unsigned n = 1; n <= older; ++n) disk.files[name(n)] = {uint8_t(n)};
        unsigned saved = 0;
        for (unsigned h = 1; h < 240; ++h)
            saved += files.save(hourOf(BASE_DAY, 0) + h * 3600, reading(hourOf(BASE_DAY, 0) + h * 3600, h)) == HourlySave::Saved;
        assert(saved == 239);
        for (unsigned n = 1; n <= older && n < 9; ++n) assert(disk.files[name(n)] == std::vector<uint8_t>{uint8_t(n)});
        assert(disk.files[name(older < 9 ? older + 1 : 9)] == damaged);
    }
    { // A name whose state is unknown is not free, and the move is tried again.
        Disk disk;
        disk.files["/x"] = {1};
        disk.stateFails = true;
        assert(!setAside(disk, FilePath("/x")) && disk.files.size() == 1);
        disk.stateFails = false;
        disk.stateErrors["/x.bad"] = EIO; // damaged metadata: the next name is used
        assert(setAside(disk, FilePath("/x")) && disk.files.count("/x.bad2"));
    }
    { // All names taken and the flash fails at each step: the damaged file stays until it has its name.
        Disk disk;
        for (unsigned n = 1; n <= 9; ++n) disk.files["/x.bad" + (n > 1 ? std::to_string(n) : "")] = {uint8_t(n)};
        disk.files["/x"] = {77};
        const auto before = disk.files;
        disk.removeFails = true;
        assert(!setAside(disk, FilePath("/x")) && disk.files == before);
        disk.removeFails = false;
        disk.renameFails = true;
        assert(!setAside(disk, FilePath("/x")) && disk.files["/x"] == std::vector<uint8_t>{77} && !disk.files.count("/x.bad9"));
        disk.renameFails = false;
        assert(setAside(disk, FilePath("/x")) && !disk.files.count("/x") && disk.files["/x.bad9"] == std::vector<uint8_t>{77});
        assert(disk.files["/x.bad8"] == std::vector<uint8_t>{8});
    }
    { // Writes that end short damage the staging file again and again. The gas archive goes on afterwards.
        Disk disk;
        PendingHours pending;
        HourlyDay day;
        assert(HourlyFiles<Disk>(disk).save(hourOf(BASE_DAY, 0), reading(hourOf(BASE_DAY, 0), 0)) == HourlySave::Saved);
        assert(pending.push(hourOf(BASE_DAY, 1), reading(hourOf(BASE_DAY, 1), 1)));
        disk.shortWrite = true;
        for (unsigned i = 0; i < 200; ++i) {
            HourlyFiles<Disk> files(disk);
            assert(pending.result(files.save(pending.hour(), pending.record())) && pending.size() == 1);
        }
        disk.shortWrite = false;
        HourlyFiles<Disk> files(disk); // as after a restart
        assert(files.promote() && files.save(pending.hour(), pending.record()) == HourlySave::Saved);
        assert(files.day(BASE_DAY, day) == FileRead::Valid && day.records[0].captured && day.records[1].sample.total == 1);
    }
    { // The same for the power archive, with the steps of writeCaptureFile().
        Disk disk;
        CaptureDay day, staged;
        day.number = BASE_DAY;
        day.revision = 1;
        uint8_t bytes[CAPTURE_RECORD_SIZE], verify[CAPTURE_RECORD_SIZE];
        const FilePath temp("/capture.pending"), path("/c20800.bin");
        const auto read = [&](const FilePath &name, CaptureDay &out) {
            return readArchiveFile(disk, name, bytes, [](size_t n) { return captureRecordSize(n); },
                                   [&](const uint8_t *data, size_t n) { return decodeCaptureDay(data, n, out); });
        };
        const auto save = [&]() {
            if (read(temp, staged) == FileRead::Invalid && !preserveCorruptCaptureStaging(disk, temp)) return false;
            encodeCaptureDay(day, bytes);
            return writeChecked(disk, temp, bytes, verify, sizeof(bytes)) && promoteCapture(disk, temp, path, path + ".bak", day, read);
        };
        disk.shortWrite = true;
        for (unsigned i = 0; i < 200; ++i) assert(!save());
        disk.shortWrite = false;
        assert(save() && read(path, staged) == FileRead::Valid && staged.number == BASE_DAY);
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
        assert(files.day(BASE_DAY, day) == FileRead::Valid && day.records[1].sample.total == 1);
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
        // The missed point stays, and the revision passes the file: else no save could replace it.
        assert(openCaptureDay(log, BASE_DAY, FileRead::Valid, conflict) && log.day.revision == 10 &&
               log.day.points[0].status == CAPTURE_MISSED);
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
            ReadResult read(const FilePath &path, uint8_t *bytes, size_t size) {
                return ++reads != 4 ? Disk::read(path, bytes, size) : ReadResult::Retry;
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
    { // C30: the rule itself.
        assert(flashFault(EIO) && flashFault(EBADMSG));
        for (int error : {0, ENOMEM, EINVAL, ENOENT, EBADF, EMFILE, EBUSY}) assert(!flashFault(error));
        assert(readResult(10, 10, EIO) == ReadResult::Done && readResult(9, 10, 0) == ReadResult::Fault);
        assert(readResult(-1, 10, EINVAL) == ReadResult::Retry && readResult(-1, 10, EIO) == ReadResult::Fault);
        FaultLog log;
        const uint32_t start = UINT32_MAX - 30000; // the millisecond counter wraps in between
        for (unsigned i = 0; i < 100; ++i) assert(!log.confirmed("/a", start + i * 599)); // 59.3 s
        assert(log.confirmed("/a", start + 60000) && log.confirmed("/a", start + 60001));
        log.clear("/a");
        assert(!log.confirmed("/a", start + 60002));
        FaultLog rare; // one minute without five attempts
        for (unsigned i = 0; i < 4; ++i) assert(!rare.confirmed("/a", i * 100000));
        assert(rare.confirmed("/a", 400000));
        FaultLog many; // files of different paths fail at the same time
        for (unsigned i = 0; i < 12; ++i)
            for (const char *name : {"/a", "/b", "/c", "/d", "/e", "/f", "/g", "/h"})
                assert(many.confirmed(name, i * 10000) == (i >= 6));
        assert(!many.confirmed("/i", 200000) && many.confirmed("/h", 200000)); // the oldest gives way
    }
    // C30: errors that a short heap can cause never end, whatever the time.
    for (int error : {ENOMEM, EINVAL}) {
        for (const std::string &name : {std::string("/gas-hour.pending"), place(BASE_DAY)}) {
            Disk disk;
            HourlyFiles<Disk> files(disk);
            files.save(hourOf(BASE_DAY, 0), reading(hourOf(BASE_DAY, 0), 0));
            if (name != place(BASE_DAY)) disk.files[name] = disk.files[place(BASE_DAY)];
            const auto before = disk.files;
            disk.errors[name] = error;
            PendingHours pending;
            pending.push(hourOf(BASE_DAY, 1), reading(hourOf(BASE_DAY, 1), 1));
            iot::UnreadableDays days;
            for (unsigned i = 0; i < 100; ++i, disk.now += 15000) {
                assert(pending.result(files.save(pending.hour(), pending.record())) && pending.size() == 1);
                HourlyDay day;
                if (name == place(BASE_DAY)) assert(files.day(BASE_DAY, day) == FileRead::Unreadable);
            }
            assert(!pending.lost() && !days.count && disk.files == before);
            disk.errors.clear();
            assert(files.save(pending.hour(), pending.record()) == HourlySave::Saved);
        }
    }
    // C30: a file that the flash never returns is set aside, and later hours are saved.
    for (int error : {EIO, EBADMSG}) {
        for (const std::string &name : {std::string("/gas-hour.pending"), place(BASE_DAY)}) {
            Disk disk;
            HourlyFiles<Disk> files(disk);
            files.save(hourOf(BASE_DAY, 0), reading(hourOf(BASE_DAY, 0), 0));
            if (name != place(BASE_DAY)) disk.files[name] = disk.files[place(BASE_DAY)];
            const auto kept = disk.files[name];
            disk.errors[name] = error;
            PendingHours pending;
            unsigned saved = 0;
            for (unsigned h = 1; h < 24 * 4; ++h) { // four days, one hour offered every 2 s
                const uint32_t hour = hourOf(BASE_DAY + h / 24, h % 24);
                pending.push(hour, reading(hour, h));
                for (unsigned i = 0; i < 40 && !pending.empty(); ++i, disk.now += 2000) {
                    const HourlySave result = files.save(pending.hour(), pending.record());
                    saved += result == HourlySave::Saved;
                    pending.result(result);
                    if (h == 1 && i < 30) assert(result == HourlySave::Failed && disk.files[name] == kept);
                }
            }
            assert(saved == 95 && !pending.lost() && pending.empty());
            assert(disk.files[name + ".bad"] == kept);
        }
    }
    { // A small file counts as written only if the flash returns the same bytes.
        const uint8_t bytes[4] = {1, 2, 3, 4};
        uint8_t verify[4];
        Disk disk;
        const FilePath path("/small");
        assert(writeChecked(disk, path, bytes, verify, sizeof(bytes)));
        disk.writeFails = true;
        assert(!writeChecked(disk, path, bytes, verify, sizeof(bytes)));
        disk.writeFails = false;
        disk.shortRead = true;
        assert(!writeChecked(disk, path, bytes, verify, sizeof(bytes)));
        disk.shortRead = false;
        disk.wrongReads["/small"] = 1;
        assert(!writeChecked(disk, path, bytes, verify, sizeof(bytes)));
        disk.stateFails = true;
        assert(!writeChecked(disk, path, bytes, verify, sizeof(bytes)));
        disk.stateFails = false;
        assert(writeChecked(disk, path, bytes, verify, sizeof(bytes)));
    }
    // C34: one read with a wrong byte is not damage. Two in a row are.
    for (int wrong : {1, 2}) {
        Disk disk;
        HourlyFiles<Disk> files(disk);
        for (unsigned h = 0; h < 3; ++h) files.save(hourOf(BASE_DAY, h), reading(hourOf(BASE_DAY, h), h));
        const auto before = disk.files;
        HourlyDay day;
        disk.wrongReads[place(BASE_DAY)] = wrong;
        assert(files.day(BASE_DAY, day) == (wrong == 1 ? FileRead::Valid : FileRead::Invalid));
        if (wrong == 1) assert(day.records[2].sample.total == 2);
        assert(disk.files == before);
        if (wrong == 2) continue;
        // The day stays in its place, and the next hour joins the earlier ones.
        disk.wrongReads[place(BASE_DAY)] = wrong;
        assert(files.save(hourOf(BASE_DAY, 3), reading(hourOf(BASE_DAY, 3), 3)) == HourlySave::Saved);
        assert(!disk.files.count(place(BASE_DAY) + ".bad"));
        assert(files.day(BASE_DAY, day) == FileRead::Valid && day.records[0].captured && day.records[3].captured);
    }
    { // C30: a day that is only read is skipped after the usual four scans.
        Disk disk;
        HourlyFiles<Disk> files(disk);
        files.save(hourOf(BASE_DAY, 0), reading(hourOf(BASE_DAY, 0), 0));
        const auto before = disk.files;
        for (bool state : {false, true}) {
            (state ? disk.stateErrors : disk.errors)[place(BASE_DAY)] = EIO;
            iot::UnreadableDays days;
            HourlyDay day;
            bool first = false, skipped = false;
            unsigned scans = 0;
            for (; !skipped && scans < 100; ++scans, disk.now += 15000) {
                const FileRead result = files.day(BASE_DAY, day);
                assert(result == (scans < 4 ? FileRead::Unreadable : FileRead::Invalid));
                skipped = result == FileRead::Invalid && days.skip(BASE_DAY, first);
            }
            assert(scans == 8 && days.count == 1 && disk.files == before);
            disk.errors.clear();
            disk.stateErrors.clear();
            assert(files.day(BASE_DAY, day) == FileRead::Valid);
        }
        // Two failures, then a good read: used, and the count starts again.
        HourlyDay day;
        for (unsigned round = 0; round < 10; ++round) {
            disk.errors[place(BASE_DAY)] = EIO;
            for (unsigned i = 0; i < 2; ++i, disk.now += 60000) assert(files.day(BASE_DAY, day) == FileRead::Unreadable);
            disk.errors.clear();
            assert(files.day(BASE_DAY, day) == FileRead::Valid);
        }
    }
    // C30: checkpoints. The faulty staging file is moved, and every day opens.
    for (int error : {EINVAL, EIO}) {
        Disk disk;
        CaptureDay staged, out;
        uint8_t bytes[CAPTURE_RECORD_SIZE];
        CaptureTracker log;
        log.newDay(BASE_DAY);
        encodeCaptureDay(log.day, bytes);
        disk.files["/capture.pending"].assign(bytes, bytes + sizeof(bytes));
        disk.errors["/capture.pending"] = error;
        unsigned opened = 0;
        for (uint32_t day = BASE_DAY + 1; day <= BASE_DAY + 30; ++day) {
            for (unsigned i = 0; i < 100 && log.day.number != day; ++i, disk.now += 5000)
                openCaptureDay(log, day, readCaptureCopies(disk, day, bytes, staged, out), out);
            opened += log.day.number == day;
        }
        assert(opened == (error == EIO ? 30u : 0u));
        const FileRead result = readArchiveFile(disk, FilePath("/capture.pending"), bytes,
            [](size_t n) { return captureRecordSize(n); }, [](const uint8_t *, size_t) { return true; });
        assert(result == (error == EIO ? FileRead::Invalid : FileRead::Unreadable));
        if (error != EIO) continue;
        assert(preserveCorruptCaptureStaging(disk, FilePath("/capture.pending")));
        assert(disk.files.count("/capture.pending.bad") && !disk.files.count("/capture.pending"));
    }
    { // C31: a cursor bank that cannot be read is neither missing nor damaged.
        Disk disk;
        const char *const paths[2] = {"/iot_gas_ack_a.bin", "/iot_gas_ack_b.bin"};
        const auto decode = [](const uint8_t *data, uint32_t &value) { value = data[1]; return data[0] == 7; };
        const auto load = [&](uint32_t (&out)[2], FileRead (&result)[2]) {
            return readCursorBanks<2>(disk, paths, decode, out, result);
        };
        uint32_t out[2] = {};
        FileRead result[2];
        assert(load(out, result) && result[0] == FileRead::Absent && result[1] == FileRead::Absent);
        disk.files[paths[0]] = {7, 41};
        disk.files[paths[1]] = {7, 42};
        for (const char *path : paths) {
            for (int error : {ENOMEM, EINVAL}) {
                disk.errors[path] = error;
                for (unsigned i = 0; i < 100; ++i, disk.now += 2000) assert(!load(out, result));
                disk.errors.clear();
            }
        }
        disk.stateFails = true;
        for (unsigned i = 0; i < 100; ++i, disk.now += 2000) assert(!load(out, result));
        disk.stateFails = false;
        assert(load(out, result) && out[0] == 41 && out[1] == 42);
        assert(result[0] == FileRead::Valid && result[1] == FileRead::Valid);
        disk.files[paths[1]] = {7}; // wrong size, and a bank the flash never returns
        assert(load(out, result) && result[0] == FileRead::Valid && result[1] == FileRead::Invalid);
        disk.files[paths[1]] = {7, 42};
        disk.errors[paths[1]] = EIO;
        unsigned busy = 0;
        for (; !load(out, result) && busy < 100; ++busy) disk.now += 15000;
        assert(busy == 4 && result[0] == FileRead::Valid && result[1] == FileRead::Invalid);
    }
    puts("hourly files: ok");
}
