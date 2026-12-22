// SPDX-License-Identifier: GPL-3.0-only
#pragma once
#include "archive_file.h"
#include <LittleFS.h>
#include <cerrno>
#include <sys/stat.h>

// LittleFS for the archive templates. LittleFS.exists() opens the file, so a
// short heap makes an existing file look absent. stat() needs no file buffer
// and reports the reason. The caller owns the filesystem lock.
namespace fort {

struct StationFiles {
    template<class Path>
    FileState state(const Path &path, size_t &size) const {
        const char *mount = LittleFS.mountpoint();
        char full[64];
        const int length = mount ? snprintf(full, sizeof(full), "%s%s", mount, path.c_str()) : -1;
        if (length <= 0 || size_t(length) >= sizeof(full)) return FileState::Unknown;
        struct stat info;
        if (::stat(full, &info) == 0) {
            size = size_t(info.st_size);
            return FileState::Present;
        }
        return errno == ENOENT ? FileState::Absent : FileState::Unknown;
    }
    // An unknown state counts as present, so nothing is overwritten.
    template<class Path>
    bool exists(const Path &path) const {
        size_t size = 0;
        return state(path, size) != FileState::Absent;
    }
    template<class Path>
    bool read(const Path &path, uint8_t *bytes, size_t size) const {
        File file = LittleFS.open(path.c_str(), "r");
        const bool ok = file && file.read(bytes, size) == size;
        if (file) file.close();
        return ok;
    }
    template<class Path>
    bool write(const Path &path, const uint8_t *bytes, size_t size) const {
        File file = LittleFS.open(path.c_str(), "w");
        if (!file) return false;
        const bool ok = file.write(bytes, size) == size;
        file.flush();
        file.close();
        return ok;
    }
    template<class Path>
    bool rename(const Path &from, const Path &to) const { return LittleFS.rename(from.c_str(), to.c_str()); }
    template<class Path>
    bool remove(const Path &path) const { return LittleFS.remove(path.c_str()); }
};

} // namespace fort
