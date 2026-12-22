// SPDX-License-Identifier: GPL-3.0-only
#pragma once
#include <cstddef>
#include <cstdint>
#include <cstdio>

// Reading an archive file has four results. Opening a file allocates memory, so
// it can fail while the file is perfectly good. Only `Invalid`, content that
// was read completely and is wrong, may ever lead to a skipped day, a lost hour
// or a quarantined file. `Unreadable` means: try again later.
namespace fort {

enum class FileRead : uint8_t { Absent, Valid, Invalid, Unreadable };
enum class FileState : uint8_t { Absent, Present, Unknown };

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
// filesystem says so, and read(path, bytes, size), which returns false when the
// file cannot be opened or gives fewer bytes.
template<class FS, class Path, class SizeValid, class Decode>
FileRead readArchiveFile(FS &fs, const Path &path, uint8_t *bytes, SizeValid sizeValid, Decode decode) {
    size_t size = 0;
    switch (fs.state(path, size)) {
        case FileState::Absent: return FileRead::Absent;
        case FileState::Unknown: return FileRead::Unreadable;
        default: break;
    }
    if (!sizeValid(size)) return FileRead::Invalid;
    if (!fs.read(path, bytes, size)) return FileRead::Unreadable;
    return decode(bytes, size) ? FileRead::Valid : FileRead::Invalid;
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
