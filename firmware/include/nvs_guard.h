// SPDX-License-Identifier: GPL-3.0-only
#pragma once
// Reads and writes of the settings memory (NVS) that cannot lose a stored value.
// Pure: station_nvs.h supplies the SDK calls, the host tests a model.
#include <stddef.h>
#include <stdint.h>
#include <string.h>

namespace fort {

// Absent is an answer only while the library can read all its pages. After one
// failed flash read it drops the page until the next start, and every key of
// that page then looks absent.
enum class NvsRead : uint8_t { Value, Absent, Unreadable };

// A blob takes one entry for the index, one for its header and one for each 32
// bytes. The SDK (nvs_storage.cpp, writeMultiPageBlob) removes the OLD value when
// a write fails half-way because NVS is full. So a write that does not fit is not
// tried. A blob over 500 bytes can need several pages and then up to 33 entries
// more (measured with the SDK source, 160,000 random writes).
constexpr size_t NVS_LOW_ENTRIES = 40, NVS_ONE_PAGE_BYTES = 500;
inline size_t nvsEntries(size_t bytes) { return 2 + (bytes + 31) / 32; }
inline bool nvsFits(size_t bytes, size_t available) {
    return available >= nvsEntries(bytes) + (bytes > NVS_ONE_PAGE_BYTES ? NVS_LOW_ENTRIES : 0);
}

// The interface of Arduino Preferences for blobs. After a read that stays
// impossible, nothing is written any more: the station waits and starts again.
template<class Api>
class GuardedNvs : public Api {
 public:
    bool begin(const char *space, bool readOnly) {
        // To write, one try: too little heap for a handle is not an unread setting.
        if (!readOnly) return Api::open(space, false) == NvsRead::Value;
        return settle([&] { return Api::open(space, true); }) == NvsRead::Value;
    }
    void end() { Api::close(); }
    // True also for a key that cannot be read, so it is never taken as absent.
    bool isKey(const char *key) {
        size_t size = 0;
        return length(key, size) != NvsRead::Absent;
    }
    size_t getBytesLength(const char *key) {
        size_t size = 0;
        return length(key, size) == NvsRead::Value ? size : 0;
    }
    size_t getBytes(const char *key, void *bytes, size_t capacity) {
        size_t size = 0;
        const NvsRead result = settle([&] {
            const NvsRead found = Api::size(key, size);
            return found != NvsRead::Value || size > capacity ? found : Api::read(key, bytes, size);
        });
        return result == NvsRead::Value && size <= capacity ? size : 0;
    }
    size_t putBytes(const char *key, const void *bytes, size_t size) {
        size_t available = 0;
        if (Api::unread() || !Api::healthy(available) || !nvsFits(size, available)) return 0;
        return Api::write(key, bytes, size) ? size : 0;
    }
    bool remove(const char *key) {
        size_t available = 0;
        return !Api::unread() && Api::healthy(available) && Api::erase(key);
    }

 private:
    NvsRead length(const char *key, size_t &size) {
        return settle([&] { return Api::size(key, size); });
    }
    template<class Read>
    NvsRead settle(Read read) {
        for (unsigned attempt = 0; attempt < 3; ++attempt) {
            if (attempt) Api::pause();
            const NvsRead result = read();
            size_t available = 0;
            if (result == NvsRead::Value || (result == NvsRead::Absent && Api::healthy(available))) return result;
        }
        Api::markUnread();
        return NvsRead::Unreadable;
    }
};

// Time until the next start when settings cannot be read: 10 s, doubled to 640 s.
inline uint32_t nvsRetryMs(uint32_t failedStarts) {
    return 10000UL << (failedStarts < 6 ? failedStarts : 6);
}

// Single records of older versions that were imported into two banks. No version
// from 4.2.0-rc.14 on reads them while a bank exists. They stay for the first
// start of this version and are removed at a later one, each only when `current`
// says that its bank was read back from flash. The mark ends with the last key.
// `other` removes leftovers outside this store under the same rule and says
// whether some are left; it is asked with false first, to look only.
constexpr char NVS_OLD_KEYS_MARK[] = "old_keys";
struct NvsOldKey { const char *key; bool current; };
template<class Store, size_t N, class Other>
unsigned removeOldKeys(Store &store, const NvsOldKey (&keys)[N], Other other) {
    unsigned left = other(false), removed = 0;
    for (const auto &old : keys) left += old.current && store.isKey(old.key);
    const bool marked = store.isKey(NVS_OLD_KEYS_MARK);
    if (left && !marked) {
        const uint8_t mark = 1;
        store.putBytes(NVS_OLD_KEYS_MARK, &mark, 1);
        return 0;
    }
    for (const auto &old : keys) {
        if (!old.current || !store.isKey(old.key)) continue;
        if (!store.remove(old.key) || store.isKey(old.key)) return removed;
        ++removed;
    }
    if (marked && !other(true)) store.remove(NVS_OLD_KEYS_MARK);
    return removed;
}

} // namespace fort
