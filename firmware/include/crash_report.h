// SPDX-License-Identifier: GPL-3.0-only
#pragma once

// Crash forensics shared by the firmware and the native tests. The ESP-IDF
// core dump itself stays in the `coredump` flash partition; this header only
// holds the copied summary and a small boot history kept in NVS.

#include <stddef.h>
#include <stdint.h>
#include <string.h>

namespace crash {

// esp_reset_reason_t values from ESP-IDF 5.5 (esp_system.h). Kept numeric so
// the native tests do not need the SDK headers.
inline const char *resetReasonName(uint8_t reason) {
  switch (reason) {
    case 1: return "power_on";
    case 2: return "external_pin";
    case 3: return "software_restart";
    case 4: return "panic";
    case 5: return "interrupt_watchdog";
    case 6: return "task_watchdog";
    case 7: return "other_watchdog";
    case 8: return "deep_sleep";
    case 9: return "brownout";
    case 10: return "sdio";
    case 11: return "usb";
    case 12: return "jtag";
    case 13: return "efuse_error";
    case 14: return "power_glitch";
    case 15: return "cpu_lockup";
    default: return "unknown";
  }
}

// A reset the operator should investigate: crash, watchdog or supply problem.
inline bool abnormalReset(uint8_t reason) {
  return (reason >= 4 && reason <= 7) || reason == 9 || reason == 14 || reason == 15;
}

constexpr uint8_t HISTORY_SCHEMA = 1;
constexpr unsigned HISTORY_ENTRIES = 8;
constexpr size_t HISTORY_BYTES = 1 + 4 + 1 + HISTORY_ENTRIES * 2 + 2;  // 24

struct BootEntry {
  uint8_t reason = 0;
  uint8_t coreDump = 0;  // 1 when a valid core dump was present at this boot
};

// Newest entry first. `boots` counts every boot since the history was created.
struct BootHistory {
  uint32_t boots = 0;
  uint8_t count = 0;
  BootEntry entries[HISTORY_ENTRIES];

  void push(uint8_t reason, bool coreDump) {
    for (unsigned i = HISTORY_ENTRIES - 1; i > 0; --i) entries[i] = entries[i - 1];
    entries[0].reason = reason;
    entries[0].coreDump = coreDump ? 1 : 0;
    if (count < HISTORY_ENTRIES) ++count;
    ++boots;
  }
};

inline uint16_t crc16(const uint8_t *data, size_t length) {
  uint16_t crc = 0xFFFF;
  for (size_t i = 0; i < length; ++i) {
    crc ^= data[i];
    for (unsigned bit = 0; bit < 8; ++bit) crc = (crc & 1) ? uint16_t((crc >> 1) ^ 0xA001) : uint16_t(crc >> 1);
  }
  return crc;
}

inline void encodeHistory(const BootHistory &history, uint8_t (&bytes)[HISTORY_BYTES]) {
  memset(bytes, 0, sizeof(bytes));
  bytes[0] = HISTORY_SCHEMA;
  for (unsigned i = 0; i < 4; ++i) bytes[1 + i] = uint8_t(history.boots >> (8 * i));
  bytes[5] = history.count;
  for (unsigned i = 0; i < HISTORY_ENTRIES; ++i) {
    bytes[6 + 2 * i] = history.entries[i].reason;
    bytes[7 + 2 * i] = history.entries[i].coreDump;
  }
  const uint16_t crc = crc16(bytes, HISTORY_BYTES - 2);
  bytes[HISTORY_BYTES - 2] = uint8_t(crc);
  bytes[HISTORY_BYTES - 1] = uint8_t(crc >> 8);
}

inline bool decodeHistory(const uint8_t *bytes, size_t length, BootHistory &history) {
  if (!bytes || length != HISTORY_BYTES || bytes[0] != HISTORY_SCHEMA) return false;
  const uint16_t crc = uint16_t(bytes[HISTORY_BYTES - 2] | (bytes[HISTORY_BYTES - 1] << 8));
  if (crc != crc16(bytes, HISTORY_BYTES - 2) || bytes[5] > HISTORY_ENTRIES) return false;
  BootHistory parsed;
  for (unsigned i = 0; i < 4; ++i) parsed.boots |= uint32_t(bytes[1 + i]) << (8 * i);
  parsed.count = bytes[5];
  for (unsigned i = 0; i < HISTORY_ENTRIES; ++i) {
    if (bytes[7 + 2 * i] > 1) return false;
    parsed.entries[i].reason = bytes[6 + 2 * i];
    parsed.entries[i].coreDump = bytes[7 + 2 * i];
  }
  history = parsed;
  return true;
}

// Copied from esp_core_dump_summary_t at boot so HTTP never touches flash for
// the summary. `present` means the stored image passed its checksum.
struct Summary {
  bool present = false;
  bool summaryValid = false;
  int32_t checkCode = 0;   // esp_core_dump_image_check() result
  uint32_t size = 0;       // stored image size in bytes
  char task[16] = {};
  char reason[64] = {};
  char elfSha[17] = {};    // first 16 hex digits, enough to match a build
  uint32_t pc = 0;
  uint32_t cause = 0;
  uint32_t vaddr = 0;
  uint32_t backtrace[16] = {};
  uint8_t depth = 0;
  bool backtraceCorrupted = false;
};

// Copies at most 16 printable characters of the SDK's hex string.
inline void copyElfPrefix(const uint8_t *source, size_t sourceLength, char (&target)[17]) {
  size_t used = 0;
  for (size_t i = 0; i < sourceLength && used < 16 && source[i]; ++i) {
    const char c = char(source[i]);
    const bool hex = (c >= '0' && c <= '9') || (c >= 'a' && c <= 'f') || (c >= 'A' && c <= 'F');
    if (!hex) break;
    target[used++] = c;
  }
  target[used] = 0;
}

}  // namespace crash
