// SPDX-License-Identifier: GPL-3.0-only
#pragma once
#include <Arduino.h>
#include <cstdint>
#include <cstdio>
#include <cerrno>
#include <cstring>
#include <string>
#include <sys/stat.h>
// A folder of the computer, given by the test.
extern std::string testMount;
// Files whose name contains this text give no answer, as when memory is short.
extern std::string testNoAnswer;
inline int testStat(const char *path, struct stat *info) {
    if (testNoAnswer.empty() || !strstr(path, testNoAnswer.c_str())) return ::stat(path, info);
    errno = ENOMEM;
    return -1;
}
#define stat(path, info) testStat(path, info)
struct File {
    FILE *file = nullptr;
    explicit operator bool() const { return file != nullptr; }
    size_t write(const uint8_t *data, size_t size) { return fwrite(data, 1, size, file); }
    void flush() { fflush(file); }
    void close() { fclose(file); file = nullptr; }
};
struct LittleFSStub {
    const char *mountpoint() const { return testMount.c_str(); }
    File open(const char *path, const char *) { File f; f.file = fopen((testMount + path).c_str(), "wb"); return f; }
    bool rename(const char *from, const char *to) { return !::rename((testMount + from).c_str(), (testMount + to).c_str()); }
    bool remove(const char *path) { return !::remove((testMount + path).c_str()); }
};
static LittleFSStub LittleFS;
