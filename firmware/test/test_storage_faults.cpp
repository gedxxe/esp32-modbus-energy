// SPDX-License-Identifier: GPL-3.0-only
// Checkpoint files: copies of one day that disagree, a cut or an error at every
// call of a save, and the clean-up of leftover days over three years.
#include "archive_retention.h"
#include "capture_archive.h"
#include <cstdio>
#include <cstdlib>
#include <map>
#include <string>
#include <vector>
using namespace fort;
#define check(x) do { if (!(x)) { printf("FAIL storage faults line %d: %s\n", __LINE__, #x); exit(1); } } while (0)

struct Cut {};
// Call `at` ends the run before (0) or after it (1), is refused (2), or tears a write (3).
struct Flash {
    std::map<std::string, std::vector<uint8_t>> files;
    int at = -1, how = 0, calls = 0;
    bool folder = true;
    template<class F> bool change(F f, std::vector<uint8_t> *torn = nullptr) {
        const bool now = calls++ == at;
        if (now && how == 0) throw Cut();
        if (now && how == 2) return false;
        const bool ok = f();
        if (now && how == 3 && torn) { torn->resize(torn->size() / 2); throw Cut(); }
        if (now && how == 1) throw Cut();
        return ok;
    }
    bool refused() { return calls++ == at && how == 2; }
    template<class P> FileState state(const P &path, size_t &size) {
        if (refused()) return FileState::Unknown;
        const auto found = files.find(path.c_str());
        if (found == files.end()) return FileState::Absent;
        size = found->second.size();
        return FileState::Present;
    }
    template<class P> bool exists(const P &path) { size_t size; return state(path, size) != FileState::Absent; }
    template<class P> ReadResult read(const P &path, uint8_t *bytes, size_t size) {
        const auto found = files.find(path.c_str());
        if (refused() || found == files.end() || found->second.size() != size) return ReadResult::Retry;
        std::copy(found->second.begin(), found->second.end(), bytes);
        return ReadResult::Done;
    }
    template<class P> bool faultConfirmed(const P &) { return false; }
    template<class P> void faultCleared(const P &) {}
    template<class P> bool write(const P &path, const uint8_t *bytes, size_t size) {
        std::vector<uint8_t> file(bytes, bytes + size);
        try {
            const bool ok = change([] { return true; }, &file);
            if (ok) files[path.c_str()] = file;
            return ok;
        } catch (Cut &) { if (how) files[path.c_str()] = file; throw; }
    }
    template<class A, class B> bool rename(const A &from, const B &to) {
        return change([&] {
            if (!files.count(from.c_str())) return false;
            const std::vector<uint8_t> bytes = files[from.c_str()];
            files.erase(from.c_str());
            files[to.c_str()] = bytes;
            return true;
        });
    }
    template<class P> bool remove(const P &path) { return change([&] { return files.erase(path.c_str()) == 1; }); }
    template<class F> bool names(F name) {
        for (const auto &file : files) if (!name(file.first.c_str() + 1)) return true;
        return folder;
    }
};

static const uint32_t DAY = 20800;
static std::string fileOf(uint32_t day) { return "/c" + std::to_string(day) + ".bin"; }
static bool save(Flash &flash, CaptureDay &day) {
    static CaptureDay staged;
    static uint8_t bytes[CAPTURE_RECORD_SIZE], verify[CAPTURE_RECORD_SIZE];
    return storeCapture(flash, day, staged, bytes, verify);
}
static FileRead load(Flash &flash, uint32_t day, CaptureDay &out) {
    CaptureDay staged;
    uint8_t bytes[CAPTURE_RECORD_SIZE];
    return readCaptureCopies(flash, day, bytes, staged, out);
}
static void sample(CaptureTracker &log, unsigned point) {
    CaptureSource source;
    source.slave = 1; source.baud = 9600; source.parity = 'N';
    source.ptNum = source.ptDen = source.ct = 1;
    source.profile = profiles::ACREL_ADL400_VERIFIED;
    const uint32_t utc = captureTarget(log.day.number, point);
    check(log.sample(utc, utc, 1000 + point, source));
}
static void put(Flash &flash, const std::string &name, const CaptureDay &day) {
    std::vector<uint8_t> bytes(CAPTURE_RECORD_SIZE);
    encodeCaptureDay(day, bytes.data());
    flash.files[name] = bytes;
}
static bool holds(Flash flash, const CaptureDay &points) {
    flash.at = -1; // the check itself has no fault
    CaptureDay file;
    if (load(flash, points.number, file) != FileRead::Valid) return false;
    for (unsigned i = 0; i < CAPTURE_COUNT; ++i)
        if (points.points[i].status == CAPTURE_RECORDED &&
            (file.points[i].status != CAPTURE_RECORDED || file.points[i].raw != points.points[i].raw)) return false;
    return true;
}

static void testDisagreement() {
    // The file holds 06:00. NVS refused that write, and the file could not be read at the
    // next start, so the station went on from an older copy: 06:00 missed, 06:30 stored.
    CaptureTracker file, ram, both;
    for (CaptureTracker *t : {&file, &ram, &both}) t->newDay(DAY);
    sample(file, 0);
    ram.day.generation = 2;
    ram.tick(captureTarget(DAY, 0) + CAPTURE_WINDOW + 1);
    sample(ram, 1);
    sample(both, 0);
    sample(both, 1);
    { // The file can be read again: the day in RAM takes over what it holds.
        Flash flash;
        put(flash, fileOf(DAY), file.day);
        CaptureTracker log = ram;
        CaptureDay found;
        const FileRead read = load(flash, DAY, found);
        check(openCaptureDay(log, DAY, read, found) && !log.continuous);
        const uint32_t revision = log.day.revision;
        check(save(flash, log.day) && log.day.revision == revision && holds(flash, both.day));
    }
    // A staging file that disagrees with its day file used to refuse every later save,
    // of this day and of all days after it. A cut or an error at every call on the way out.
    for (uint32_t today : {DAY, DAY + 1}) for (int how = 0; how < 4; ++how) for (bool reached = true; reached;) {
        static int at = 0;
        Flash flash;
        put(flash, fileOf(DAY), file.day);
        put(flash, "/capture.pending", ram.day);
        CaptureTracker log;
        if (today == DAY) log = ram; else log.newDay(today);
        flash.at = at++;
        flash.how = how;
        bool cut = false, saved = false;
        for (unsigned attempt = 0; attempt < 4 && !saved; ++attempt) {
            try { saved = save(flash, log.day); } catch (Cut &) {
                cut = true;
                CaptureDay found;
                if (today == DAY && load(flash, today, found) == FileRead::Valid) log.restore(found);
            }
        }
        reached = flash.calls >= at;
        if (!reached) at = 0;
        flash.at = -1;
        check(saved && !flash.files.count("/capture.pending") && flash.files.count("/capture.pending.bad"));
        // A second fault, a cut while both copies are joined, can cost the file the staged
        // point. Its bytes are in the .bad file then. A point of the file is never lost.
        check(holds(flash, file.day) && holds(flash, log.day));
        if (!cut && how != 2) check(holds(flash, both.day));
    }
}
// The clock ran ahead: the file says 06:30 was missed, and NVS refused that write. After a
// restart with the right time the file cannot be read, and 06:30 is really recorded.
static void testMissedAndRecorded() {
    CaptureTracker file, ram;
    for (CaptureTracker *t : {&file, &ram}) { t->newDay(DAY); sample(*t, 0); }
    file.tick(captureTarget(DAY, 1) + CAPTURE_WINDOW + 1);
    ram.restore(ram.day);
    sample(ram, 1);
    check(file.day.points[1].status == CAPTURE_MISSED && ram.day.points[1].status == CAPTURE_RECORDED);
    for (unsigned extra = 0; extra < 3; ++extra) { // the file older, equal and newer
        file.day.revision = ram.day.revision - 1 + extra;
        Flash flash;
        put(flash, fileOf(DAY), file.day);
        CaptureTracker log = ram;
        CaptureDay found;
        const FileRead read = load(flash, DAY, found);
        check(openCaptureDay(log, DAY, read, found) && log.day.points[1].status == CAPTURE_RECORDED);
        check(save(flash, log.day) && holds(flash, ram.day)); // promotion does not refuse
        // The same with the reading in the staging file, and with both copies exchanged.
        for (bool exchanged : {false, true}) {
            Flash two;
            put(two, fileOf(DAY), exchanged ? ram.day : file.day);
            put(two, "/capture.pending", exchanged ? file.day : ram.day);
            CaptureDay day = file.day;
            check(save(two, day) && holds(two, ram.day) && !two.files.count("/capture.pending"));
            check(save(two, day) && holds(two, ram.day)); // and it stays so
        }
    }
    // Two different readings of one point: the file wins, it may have been uploaded.
    CaptureDay other = ram.day;
    other.points[1].raw += 5;
    check(joinCaptureDay(other, ram.day) && other.points[1].raw == ram.day.points[1].raw);
    // Random pairs of copies: a reading is never lost, the result can replace both.
    unsigned seed = 7;
    for (unsigned run = 0; run < 20000; ++run) {
        CaptureDay a = file.day, b = file.day;
        for (CaptureDay *day : {&a, &b}) {
            seed = seed * 1103515245 + 12345;
            day->revision = 1 + (seed >> 28);
            for (unsigned i = 0; i < CAPTURE_COUNT; ++i) {
                seed = seed * 1103515245 + 12345;
                day->points[i] = ram.day.points[0];
                day->points[i].status = uint8_t((seed >> 16) % 3);
                day->points[i].raw += (seed >> 20) % 2;
            }
        }
        CaptureDay joined = a;
        joinCaptureDay(joined, b);
        check(captureExtends(joined, b) && (newerCaptureDay(joined, b) || captureExtends(b, joined)));
        for (unsigned i = 0; i < CAPTURE_COUNT; ++i)
            check((a.points[i].status == CAPTURE_RECORDED || b.points[i].status == CAPTURE_RECORDED) ==
                  (joined.points[i].status == CAPTURE_RECORDED));
    }
}
static void testEveryCall() {
    for (int how = 0; how < 4; ++how) for (int at = 0;; ++at) {
        Flash flash;
        flash.at = at;
        flash.how = how;
        CaptureTracker log;
        log.newDay(DAY);
        for (unsigned point = 0; point < 4; ++point) {
            const CaptureDay before = log.day; // saved in the last round
            sample(log, point);
            bool ok = false;
            for (unsigned attempt = 0; attempt < 3 && !ok; ++attempt) try { ok = save(flash, log.day); } catch (Cut &) {
                CaptureDay found;
                const FileRead read = load(flash, DAY, found);
                if (point) check(read == FileRead::Valid);
                if (read == FileRead::Valid) log.restore(found); else log.newDay(DAY);
            }
            check(ok && holds(flash, before) && holds(flash, log.day));
        }
        if (flash.calls <= at) break;
    }
}
static void testLeftovers() {
    const auto capture = [](uint32_t day) { return FilePath(fileOf(day).c_str()); };
    const auto csv = [](uint32_t day) { return FilePath(("/d" + std::to_string(day) + ".csv").c_str()); };
    for (unsigned off : {1u, 2u, 6u}) { // days without a record in each week
        Flash flash;
        flash.files["/c20000.bin.bad"] = flash.files["/qc20000.bin"] = {1};
        std::vector<uint32_t> recorded;
        for (uint32_t day = DAY; day < DAY + 1100; ++day) {
            if (day % 7 < off) continue;
            recorded.push_back(day);
            for (const auto &path : {capture(day), csv(day)}) flash.files[path.c_str()] = {1};
            retireProductionCopies(flash, capture(day - ARCHIVE_HISTORY_DAYS));
            retireProductionCopies(flash, csv(day - ARCHIVE_HISTORY_DAYS));
            const size_t before = flash.files.size();
            check(retireLeftoverDays(flash, day, capture, csv) && before - flash.files.size() <= 2);
            check(flash.files.size() <= 2 + 2 * LEFTOVER_KEEP_DAYS); // bounded for ever
            for (size_t i = recorded.size(); i-- > 0 && day - recorded[i] < ARCHIVE_HISTORY_DAYS;)
                check(flash.exists(capture(recorded[i])) && flash.exists(csv(recorded[i])));
        }
        check(flash.files.count("/c20000.bin.bad") && flash.files.count("/qc20000.bin"));
    }
    Flash flash;
    for (uint32_t day = DAY; day < DAY + LEFTOVER_KEEP_DAYS; ++day) flash.files[fileOf(day)] = {1};
    flash.files[fileOf(DAY + 5) + ".bak"] = {1}; // a backup is not one more day
    // A clock that is years ahead removes nothing while there are only 62 days.
    const auto all = flash.files;
    for (uint32_t jump = 0; jump < 5; ++jump)
        check(retireLeftoverDays(flash, DAY + 3000 + jump, capture, csv) && flash.files == all);
    flash.files[fileOf(DAY + LEFTOVER_KEEP_DAYS)] = {1};
    const auto more = flash.files;
    check(retireLeftoverDays(flash, DAY + ARCHIVE_HISTORY_DAYS, capture, csv) && flash.files == more); // still in its 31 days
    flash.folder = false; // an incomplete list proves nothing
    check(!retireLeftoverDays(flash, DAY + 100, capture, csv) && flash.files == more);
    flash.folder = true;
    check(retireLeftoverDays(flash, DAY + 100, capture, csv));
    check(!flash.files.count(fileOf(DAY)) && flash.files.size() == more.size() - 1);
}
int main() {
    testDisagreement();
    testMissedAndRecorded();
    testEveryCall();
    testLeftovers();
    puts("PASS: disagreeing checkpoint copies, a cut and an error at every call of a save, leftover days over three years");
}
