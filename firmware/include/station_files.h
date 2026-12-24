// SPDX-License-Identifier: GPL-3.0-only
#pragma once
#include "archive_file.h"
#include <LittleFS.h>
#include <dirent.h>
#include <esp_heap_caps.h>
#include <fcntl.h>
#include <sys/stat.h>
#include <unistd.h>

// LittleFS for the archive templates. LittleFS.exists() opens the file, so a
// short heap makes an existing file look absent. stat() needs no file buffer
// and reports the reason. Reads use the POSIX calls for the same two reasons: a
// FILE takes a buffer of one flash block, and LittleFS.open() hides the error.
// The caller owns the filesystem lock.
namespace fort {

inline FaultLog &stationFaults() {
    static FaultLog log;
    return log;
}

struct StationFiles {
    template<class Path>
    FileState state(const Path &path, size_t &size) const {
        char full[64];
        if (!fullPath(path.c_str(), full)) return FileState::Unknown;
        struct stat info;
        if (::stat(full, &info) == 0) {
            size = size_t(info.st_size);
            return FileState::Present;
        }
        return errno == ENOENT ? FileState::Absent : flashFault(errno) ? FileState::Fault : FileState::Unknown;
    }
    // An unknown state counts as present, so nothing is overwritten.
    template<class Path>
    bool exists(const Path &path) const {
        size_t size = 0;
        return state(path, size) != FileState::Absent;
    }
    template<class Path>
    ReadResult read(const Path &path, uint8_t *bytes, size_t size) const {
        return readFile(path.c_str(), bytes, size);
    }
    // After a failed read: the flash itself does not return the whole file.
    template<class Path>
    bool faulty(const Path &path) const { return readFault(path.c_str()); }
    template<class Path>
    bool faultConfirmed(const Path &path) const { return countFault(path.c_str()); }
    template<class Path>
    void faultCleared(const Path &path) const { stationFaults().clear(path.c_str()); }
    template<class Path>
    bool write(const Path &path, const uint8_t *bytes, size_t size) const {
        faultCleared(path);
        File file = LittleFS.open(path.c_str(), "w");
        if (!file) return false;
        const bool ok = file.write(bytes, size) == size;
        file.flush();
        file.close();
        return ok;
    }
    template<class Path>
    bool rename(const Path &from, const Path &to) const {
        if (!LittleFS.rename(from.c_str(), to.c_str())) return false;
        faultCleared(from);
        faultCleared(to);
        return true;
    }
    template<class Path>
    bool remove(const Path &path) const {
        if (!LittleFS.remove(path.c_str())) return false;
        faultCleared(path);
        return true;
    }

    // Every name in the root folder, until `name` returns false. False: the
    // folder could not be read to its end. File::openNextFile() opens each file
    // and ends without an error when memory is short.
    template<class Name>
    bool names(Name name) const {
        char root[64];
        DIR *folder = fullPath("/", root) ? ::opendir(root) : nullptr;
        if (!folder) return false;
        bool whole = false, more = true;
        while (more) {
            errno = 0;
            const struct dirent *item = ::readdir(folder);
            whole = item || errno == 0;
            more = item && name(item->d_name);
        }
        ::closedir(folder);
        return whole;
    }

private:
    // Below this, a failed read is not counted as a flash fault. The driver
    // needs a temporary buffer when a file cache lies outside the main RAM, and
    // LittleFS reports a missing one as EIO.
    static constexpr uint32_t FAULT_MIN_BLOCK = 4096;

    // Separate functions, so that their buffers do not add to a caller's frame.
    __attribute__((noinline)) static bool fullPath(const char *path, char (&full)[64]) {
        const char *mount = LittleFS.mountpoint();
        const int length = mount ? snprintf(full, sizeof(full), "%s%s", mount, path) : -1;
        return length > 0 && size_t(length) < sizeof(full);
    }
    __attribute__((noinline)) static ReadResult readFile(const char *path, uint8_t *bytes, size_t size) {
        char full[64];
        if (!fullPath(path, full)) return ReadResult::Retry;
        const int file = ::open(full, O_RDONLY);
        if (file < 0) return readResult(-1, size, errno);
        const long got = long(::read(file, bytes, size));
        const int error = errno; // close() may change it
        ::close(file);
        return readResult(got, size, error);
    }
    __attribute__((noinline)) static bool readFault(const char *path) {
        char full[64];
        uint8_t part[128];
        if (!fullPath(path, full)) return false;
        const int file = ::open(full, O_RDONLY);
        if (file < 0) return flashFault(errno);
        long got;
        do got = long(::read(file, part, sizeof(part))); while (got > 0);
        const int error = errno; // close() may change it
        ::close(file);
        return got < 0 && flashFault(error);
    }
    __attribute__((noinline)) static bool countFault(const char *path) {
        if (heap_caps_get_largest_free_block(MALLOC_CAP_INTERNAL | MALLOC_CAP_8BIT) < FAULT_MIN_BLOCK) return false;
        return stationFaults().confirmed(path, millis());
    }
};

} // namespace fort
