// SPDX-License-Identifier: GPL-3.0-only
#pragma once
// The flash of the soak test: files in memory. The test sees every access and
// can refuse it, cut it short or end the run there (a power cut).
// Rules of LittleFS that matter here: the old content stays until the new one is
// flushed, a new name exists with size 0 from its first open, and a rename is atomic.
//
// station_files.h uses the POSIX calls. The overloads below fit its arguments better
// than the functions of the system. close(int) cannot be told apart, so it is a macro.
#include <algorithm>
#include <cerrno>
#include <cstdint>
#include <cstdio>
#include <cstring>
#include <fcntl.h>
#include <functional>
#include <map>
#include <string>
#include <sys/stat.h>
#include <sys/types.h>
#include <unistd.h>
#include <Arduino.h>

struct SoakFlash {
    enum Access { Stat, OpenRead, Read, OpenWrite, Write, Rename, Remove };
    std::map<std::string, std::string> files;
    std::map<int, std::pair<std::string, size_t>> handles;
    int next = 3;
    // An errno refuses the access. For Write, a negative value stores half of the data.
    // `after` is false before an access, and true after a change of the flash.
    std::function<int(Access, const std::string &name, bool after)> access;
    int begin(Access a, const std::string &name) { return access ? access(a, name, false) : 0; }
    void done(Access a, const std::string &name) { if (access) access(a, name, true); }
};
extern SoakFlash flash;

inline std::string soakName(const char *path) { return !strncmp(path, "/fs/", 4) ? path + 3 : path; }
template<size_t N> int stat(char (&path)[N], struct stat *info) {
    const std::string name = soakName(path);
    errno = flash.begin(SoakFlash::Stat, name);
    if (errno) return -1;
    const auto found = flash.files.find(name);
    if (found == flash.files.end()) { errno = ENOENT; return -1; }
    info->st_size = off_t(found->second.size());
    return 0;
}
template<size_t N> int open(char (&path)[N], int) {
    const std::string name = soakName(path);
    errno = flash.begin(SoakFlash::OpenRead, name);
    if (errno) return -1;
    if (!flash.files.count(name)) { errno = ENOENT; return -1; }
    flash.handles[flash.next] = {name, 0};
    return flash.next++;
}
inline long read(int file, uint8_t *bytes, size_t size) {
    auto &f = flash.handles.at(file);
    errno = flash.begin(SoakFlash::Read, f.first);
    if (errno) return -1;
    const std::string &content = flash.files[f.first];
    const size_t n = f.second < content.size() ? std::min(size, content.size() - f.second) : 0;
    memcpy(bytes, content.data() + f.second, n);
    f.second += n;
    return long(n);
}
inline int soakClose(int file) { flash.handles.erase(file); return 0; }

struct File {
    std::string name, data;
    size_t at = 0;
    bool ok = false, writing = false;
    explicit operator bool() const { return ok; }
    size_t size() const { return data.size(); }
    bool seek(uint32_t to) { at = to; return to <= data.size(); }
    size_t read(uint8_t *out, size_t n) {
        errno = flash.begin(SoakFlash::Read, name);
        if (errno) return 0;
        n = at < data.size() ? std::min(n, data.size() - at) : 0;
        memcpy(out, data.data() + at, n);
        at += n;
        return n;
    }
    size_t write(const uint8_t *bytes, size_t n) {
        const int fault = flash.begin(SoakFlash::Write, name);
        if (fault > 0) return 0;
        if (fault < 0) n /= 2;
        data.append(reinterpret_cast<const char *>(bytes), n);
        return n;
    }
    void flush() {
        if (!writing) return;
        flash.files[name] = data;
        writing = false;
        flash.done(SoakFlash::Write, name);
    }
    void soakClose() { flush(); ok = false; }
};
struct LittleFSStub {
    const char *mountpoint() const { return "/fs"; }
    File open(const char *path, const char *mode) {
        File f;
        f.name = path;
        const auto found = flash.files.find(f.name);
        const bool present = found != flash.files.end();
        if (*mode == 'r') {
            if (flash.begin(SoakFlash::OpenRead, f.name) || !present) return f;
            f.data = found->second;
        } else {
            if (flash.begin(SoakFlash::OpenWrite, f.name)) return f;
            if (*mode == 'a' && present) f.data = found->second;
            if (!present) {
                flash.files[f.name];
                flash.done(SoakFlash::OpenWrite, f.name);
            }
            f.writing = true;
        }
        f.ok = true;
        return f;
    }
    bool rename(const char *from, const char *to) {
        if (flash.begin(SoakFlash::Rename, from) || !flash.files.count(from)) return false;
        flash.files[to] = flash.files[from];
        flash.files.erase(from);
        flash.done(SoakFlash::Rename, to);
        return true;
    }
    bool remove(const char *path) {
        if (flash.begin(SoakFlash::Remove, path) || !flash.files.count(path)) return false;
        flash.files.erase(path);
        flash.done(SoakFlash::Remove, path);
        return true;
    }
};
static LittleFSStub LittleFS;
static_assert(sizeof(&Serial), "used in every file"); // no warning about an unused console
#define close(...) soakClose(__VA_ARGS__)
