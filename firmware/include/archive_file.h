// SPDX-License-Identifier: GPL-3.0-only
#pragma once
#include <cerrno>
#include <cstddef>
#include <cstdint>
#include <cstdio>
#include <cstring>

#ifndef EBADMSG
#define EBADMSG 77 // missing in MinGW; the value of newlib
#endif

// Reading an archive file has four results. Opening a file allocates memory, so
// it can fail while the file is perfectly good. Only `Invalid` may ever lead to
// a skipped day, a lost hour or a quarantined file. It means that the content
// was read completely and is wrong twice in a row, or that the flash fails to return this file
// again and again (FaultLog). `Unreadable` means: try again later.
namespace fort {

enum class FileRead : uint8_t { Absent, Valid, Invalid, Unreadable };
enum class FileState : uint8_t { Absent, Present, Unknown, Fault };
enum class ReadResult : uint8_t { Done, Retry, Fault };

// LittleFS reports a failed flash access as EIO and damaged metadata or data
// blocks as EBADMSG. Every other error can have a passing cause. A file
// descriptor that cannot be allocated arrives as EINVAL, for example.
inline bool flashFault(int error) { return error == EIO || error == EBADMSG; }
// `got` is negative when open or read failed with `error`.
inline ReadResult readResult(long got, size_t size, int error) {
    if (got >= 0) return size_t(got) == size ? ReadResult::Done : ReadResult::Fault;
    return flashFault(error) ? ReadResult::Fault : ReadResult::Retry;
}

// Flash faults by file name. A fault is confirmed after five failed attempts
// over at least one minute without a good read in between. The owner holds the
// filesystem lock. Several names are kept, because the hourly, checkpoint and
// upload paths can each wait for a different file.
class FaultLog {
public:
    static constexpr uint8_t ATTEMPTS = 5, NAMES = 8;
    static constexpr uint32_t PERIOD_MS = 60000;

    bool confirmed(const char *path, uint32_t now) {
        const uint32_t name = hash(path);
        Entry *entry = nullptr;
        for (Entry &e : entries_) if (e.count && e.name == name) entry = &e;
        if (!entry) {
            entry = entries_;
            for (Entry &e : entries_) {
                if (!e.count) { entry = &e; break; }
                if (uint32_t(now - e.last) > uint32_t(now - entry->last)) entry = &e;
            }
            entry->name = name;
            entry->first = now;
            entry->count = 0;
        }
        entry->last = now;
        if (entry->count == CONFIRMED) return true;
        if (entry->count < ATTEMPTS) ++entry->count;
        if (entry->count < ATTEMPTS || uint32_t(now - entry->first) < PERIOD_MS) return false;
        entry->count = CONFIRMED;
        return true;
    }
    // After a good read, and when the name gets other content.
    void clear(const char *path) {
        const uint32_t name = hash(path);
        for (Entry &e : entries_) if (e.name == name) e.count = 0;
    }

private:
    static constexpr uint8_t CONFIRMED = 255;
    struct Entry { uint32_t name = 0, first = 0, last = 0; uint8_t count = 0; };
    Entry entries_[NAMES];
    static uint32_t hash(const char *path) {
        uint32_t value = 2166136261u;
        for (; *path; ++path) value = (value ^ uint8_t(*path)) * 16777619u;
        return value;
    }
};

// Path without heap use, accepted by the archive templates.
struct FilePath {
    char text[32] = {};
    FilePath() {}
    FilePath(const char *path) { snprintf(text, sizeof(text), "%s", path); }
    FilePath operator+(const char *suffix) const {
        FilePath out(text);
        size_t n = 0;
        while (out.text[n]) ++n;
        snprintf(out.text + n, sizeof(out.text) - n, "%s", suffix);
        return out;
    }
    const char *c_str() const { return text; }
};

// FS must provide state(path, size), which reports Absent only when the
// filesystem says so, read(path, bytes, size), and the two calls of FaultLog as
// faultConfirmed(path) and faultCleared(path).
template<class FS, class Path, class SizeValid, class Decode>
FileRead readArchiveFile(FS &fs, const Path &path, uint8_t *bytes, SizeValid sizeValid, Decode decode) {
    size_t size = 0;
    switch (fs.state(path, size)) {
        case FileState::Absent: return FileRead::Absent;
        case FileState::Unknown: return FileRead::Unreadable;
        case FileState::Fault: return fs.faultConfirmed(path) ? FileRead::Invalid : FileRead::Unreadable;
        default: break;
    }
    if (!sizeValid(size)) return FileRead::Invalid;
    // The filesystem does not check the content, so one read can return wrong bytes.
    for (unsigned attempt = 0; attempt < 2; ++attempt) {
        switch (fs.read(path, bytes, size)) {
            case ReadResult::Retry: return FileRead::Unreadable;
            case ReadResult::Fault: return fs.faultConfirmed(path) ? FileRead::Invalid : FileRead::Unreadable;
            default: fs.faultCleared(path);
        }
        if (decode(bytes, size)) return FileRead::Valid;
    }
    return FileRead::Invalid;
}

// Write a small file and compare what the flash returns. The caller provides
// the second buffer, so no frame grows by a file size.
template<class FS, class Path>
bool writeChecked(FS &fs, const Path &path, const uint8_t *bytes, uint8_t *verify, size_t size) {
    size_t stored = 0;
    return fs.write(path, bytes, size) && fs.state(path, stored) == FileState::Present && stored == size &&
           fs.read(path, verify, size) == ReadResult::Done && !memcmp(bytes, verify, size);
}

// Both banks of a delivery cursor. False: a bank could not be read, ask again.
// Otherwise result[] is Absent, Valid or Invalid for each bank.
template<size_t SIZE, class FS, class Cursor, class Decode>
bool readCursorBanks(FS &fs, const char *const (&paths)[2], Decode decode, Cursor (&out)[2], FileRead (&result)[2]) {
    for (unsigned bank = 0; bank < 2; ++bank) {
        uint8_t bytes[SIZE];
        result[bank] = readArchiveFile(fs, FilePath(paths[bank]), bytes, [](size_t size) { return size == SIZE; },
                                       [&](const uint8_t *data, size_t) { return decode(data, out[bank]); });
        if (result[bank] == FileRead::Unreadable) return false;
    }
    return true;
}

// State of a name for file systems without state(), for example in host tests.
template<class FS, class Path>
auto nameState(FS &fs, const Path &path, int) -> decltype(fs.state(path, *static_cast<size_t *>(nullptr))) {
    size_t size = 0;
    return fs.state(path, size);
}
template<class FS, class Path>
FileState nameState(FS &fs, const Path &path, long) {
    return fs.exists(path) ? FileState::Present : FileState::Absent;
}

// Rename a damaged file to the first free name from .bad to .bad9, so that its
// bytes stay available for inspection. When all names are taken, the file takes
// the place of .bad9: a full set of names must never stop the recording, and the
// newest file is kept, because after a flash fault it can still be good.
// False: the file system did not answer or did not change the names, try again.
template<class FS, class Path>
__attribute__((noinline)) bool setAside(FS &fs, const Path &path) {
    for (char n = '1';; ++n) {
        const char suffix[] = {'.', 'b', 'a', 'd', n > '1' ? n : '\0', '\0'};
        const Path name = path + suffix;
        const FileState state = nameState(fs, name, 0);
        if (state == FileState::Unknown) return false;
        if (state == FileState::Absent) return fs.rename(path, name);
        if (n == '9') return fs.remove(name) && fs.rename(path, name);
    }
}

// The promotion templates accept validators of both kinds. A plain bool cannot
// tell a failed open from damage.
inline bool fileValid(bool valid) { return valid; }
inline bool fileValid(FileRead read) { return read == FileRead::Valid; }
inline bool fileUnreadable(bool) { return false; }
inline bool fileUnreadable(FileRead read) { return read == FileRead::Unreadable; }
inline bool damagedResult(bool) { return false; }
inline FileRead damagedResult(FileRead) { return FileRead::Invalid; }

} // namespace fort
