// SPDX-License-Identifier: GPL-3.0-only
#pragma once
// The settings memory of the station, for both cores. See nvs_guard.h.
#include <atomic>
#include <nvs.h>
#include "nvs_guard.h"

namespace fort {

class EspNvs {
 public:
    EspNvs() = default;
    EspNvs(const EspNvs &) = delete;
    EspNvs &operator=(const EspNvs &) = delete;
    ~EspNvs() { close(); }
    // One flag for the whole partition: after it, defaults or an older bank may be in use.
    static std::atomic<bool> &unread() {
        static std::atomic<bool> flag{false};
        return flag;
    }
    // False: a page was dropped after a failed flash read, or NVS did not start.
    static bool healthy(size_t &available) {
        nvs_stats_t stats{};
        if (nvs_get_stats(nullptr, &stats) != ESP_OK) return false;
        available = stats.available_entries;
        return true;
    }

 protected:
    NvsRead open(const char *space, bool readOnly) {
        close();
        return result(nvs_open(space, readOnly ? NVS_READONLY : NVS_READWRITE, &handle_));
    }
    void close() {
        if (handle_) nvs_close(handle_);
        handle_ = 0;
    }
    NvsRead size(const char *key, size_t &size) {
        size = 0;
        return handle_ ? result(nvs_get_blob(handle_, key, nullptr, &size)) : NvsRead::Absent;
    }
    NvsRead read(const char *key, void *bytes, size_t size) {
        return handle_ ? result(nvs_get_blob(handle_, key, bytes, &size)) : NvsRead::Absent;
    }
    bool write(const char *key, const void *bytes, size_t size) {
        return handle_ && nvs_set_blob(handle_, key, bytes, size) == ESP_OK && nvs_commit(handle_) == ESP_OK;
    }
    bool erase(const char *key) {
        return handle_ && nvs_erase_key(handle_, key) == ESP_OK && nvs_commit(handle_) == ESP_OK;
    }
    static void markUnread() { unread() = true; }
    static void pause();

 private:
    static NvsRead result(esp_err_t error) {
        return error == ESP_OK ? NvsRead::Value : error == ESP_ERR_NVS_NOT_FOUND ? NvsRead::Absent : NvsRead::Unreadable;
    }
    nvs_handle_t handle_ = 0;
};
using StationNvs = GuardedNvs<EspNvs>;

} // namespace fort
