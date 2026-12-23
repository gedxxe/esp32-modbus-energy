// SPDX-License-Identifier: GPL-3.0-only
#include "gas_trend_archive.h"
#include "station_files.h"

namespace fort { namespace iot {
namespace {

constexpr uint32_t LOCK_TIMEOUT_MS = 200;

class Lock {
    SemaphoreHandle_t owned;
public:
    explicit Lock(SemaphoreHandle_t lock):
        owned(lock && xSemaphoreTake(lock, pdMS_TO_TICKS(LOCK_TIMEOUT_MS)) == pdTRUE ? lock : nullptr) {}
    ~Lock() { if (owned) xSemaphoreGive(owned); }
    explicit operator bool() const { return owned != nullptr; }
};

// Streams one record at a time; nothing of the backlog is held in RAM.
struct LittleFsTrendAdapter {
    struct Reader {
        File file;
        explicit operator bool() const { return bool(file); }
        size_t size() const { return file.size(); }
        size_t read(uint8_t *out, size_t n) { return file.read(out, n); }
        bool seek(size_t at) { return file.seek(uint32_t(at)); }
    };
    bool exists(const char *path) { return StationFiles().exists(FilePath(path)); }
    bool faultConfirmed(const char *path) {
        const FilePath name(path);
        return StationFiles().faulty(name) && StationFiles().faultConfirmed(name);
    }
    void faultCleared(const char *path) { StationFiles().faultCleared(FilePath(path)); }
    bool remove(const char *path) { return LittleFS.remove(path); }
    bool rename(const char *from, const char *to) { return LittleFS.rename(from, to); }
    bool create(const char *path, const uint8_t *data, size_t size) { return write(path, "w", data, size); }
    bool append(const char *path, const uint8_t *data, size_t size) { return write(path, "a", data, size); }
    Reader open(const char *path) {
        Reader reader;
        reader.file = LittleFS.open(path, "r");
        return reader;
    }
private:
    static bool write(const char *path, const char *mode, const uint8_t *data, size_t size) {
        File file = LittleFS.open(path, mode);
        if (!file) return false;
        const bool written = file.write(data, size) == size;
        file.flush();
        file.close();
        return written;
    }
};

LittleFsTrendAdapter adapter;
TrendRing<LittleFsTrendAdapter> ring(adapter, 0);
SemaphoreHandle_t filesystem = nullptr;
bool ready = false;

TrendIo storeResult(TrendStore result) {
    switch (result) {
        case TrendStore::Stored: return TrendIo::Done;
        case TrendStore::Exists: return TrendIo::Exists;
        case TrendStore::Refused: return TrendIo::Empty;
        default: return TrendIo::Failed;
    }
}

} // namespace

TrendIo trendArchiveBegin(SemaphoreHandle_t lock, uint32_t fingerprint) {
    filesystem = lock;
    ring = TrendRing<LittleFsTrendAdapter>(adapter, fingerprint);
    Lock guard(filesystem);
    if (!guard) return TrendIo::Busy;
    ready = ring.recover();
    return ready ? TrendIo::Done : TrendIo::Failed;
}

TrendIo trendArchiveCapture(const TrendPoint &point) {
    if (!ready) return TrendIo::Failed;
    Lock guard(filesystem);
    if (!guard) return TrendIo::Busy;
    return storeResult(ring.capture(point));
}

TrendIo trendArchiveRetire(uint32_t slot, bool accepted) {
    if (!ready) return TrendIo::Failed;
    Lock guard(filesystem);
    if (!guard) return TrendIo::Busy;
    return storeResult(ring.retire(slot, accepted));
}

TrendIo trendArchiveNext(uint32_t now, uint32_t before, TrendPoint &out) {
    if (!ready) return TrendIo::Failed;
    Lock guard(filesystem);
    if (!guard) return TrendIo::Busy;
    switch (ring.next(now, before, out)) {
        case TrendNext::Found: return TrendIo::Done;
        case TrendNext::Empty: return TrendIo::Empty;
        default: return TrendIo::Failed;
    }
}

void trendArchiveAnswered(uint32_t slot) { ring.answered(slot); }

TrendCounters trendArchiveCounters() { return ring.counters(); }

}} // namespace fort::iot
