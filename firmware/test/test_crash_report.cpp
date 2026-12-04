// SPDX-License-Identifier: GPL-3.0-only
#include <assert.h>
#include <stdio.h>
#include <string.h>

#include "crash_report.h"

int main() {
  using namespace crash;
  assert(!strcmp(resetReasonName(1), "power_on"));
  assert(!strcmp(resetReasonName(4), "panic"));
  assert(!strcmp(resetReasonName(9), "brownout"));
  assert(!strcmp(resetReasonName(200), "unknown"));
  assert(abnormalReset(4) && abnormalReset(6) && abnormalReset(9) && abnormalReset(15));
  assert(!abnormalReset(1) && !abnormalReset(3) && !abnormalReset(2));

  BootHistory history;
  for (unsigned i = 0; i < HISTORY_ENTRIES + 3; ++i) history.push(uint8_t(1 + i % 9), i == HISTORY_ENTRIES + 2);
  assert(history.count == HISTORY_ENTRIES && history.boots == HISTORY_ENTRIES + 3);
  assert(history.entries[0].coreDump == 1 && history.entries[1].coreDump == 0);
  assert(history.entries[0].reason == uint8_t(1 + (HISTORY_ENTRIES + 2) % 9));

  uint8_t bytes[HISTORY_BYTES];
  encodeHistory(history, bytes);
  BootHistory decoded;
  assert(decodeHistory(bytes, sizeof(bytes), decoded));
  assert(decoded.boots == history.boots && decoded.count == history.count);
  for (unsigned i = 0; i < HISTORY_ENTRIES; ++i)
    assert(decoded.entries[i].reason == history.entries[i].reason && decoded.entries[i].coreDump == history.entries[i].coreDump);

  // Every single-byte corruption, wrong length and wrong schema are rejected.
  for (size_t i = 0; i < sizeof(bytes); ++i) {
    uint8_t damaged[HISTORY_BYTES];
    memcpy(damaged, bytes, sizeof(bytes));
    damaged[i] ^= 0x40;
    BootHistory untouched = decoded;
    assert(!decodeHistory(damaged, sizeof(damaged), untouched));
    assert(untouched.boots == decoded.boots);
  }
  assert(!decodeHistory(bytes, sizeof(bytes) - 1, decoded));
  assert(!decodeHistory(nullptr, sizeof(bytes), decoded));

  char prefix[17];
  const uint8_t sha[] = "6445df2bc0123456789abcdef";
  copyElfPrefix(sha, sizeof(sha), prefix);
  assert(!strcmp(prefix, "6445df2bc0123456"));
  const uint8_t junk[] = {'a', 'b', 0x07, 'c', 0};
  copyElfPrefix(junk, sizeof(junk), prefix);
  assert(!strcmp(prefix, "ab"));
  assert(compareElfPrefixes("6391c10a1","6391C10A190505dd")==ElfMatch::Match);
  assert(compareElfPrefixes("6391c10a1","0c31ad322")==ElfMatch::Different);
  assert(compareElfPrefixes("","0c31ad322")==ElfMatch::Unknown);
  assert(compareElfPrefixes("6391c10","6391c10")==ElfMatch::Unknown);
  assert(compareElfPrefixes("6391c10a?","6391c10a1")==ElfMatch::Unknown);
  assert(!strcmp(elfMatchName(ElfMatch::Different),"different"));

  const uint8_t downloadId = apiPathId("/api/crash/download");
  assert(downloadId > 1 && !strcmp(API_PATHS[downloadId], "/api/crash/download"));
  assert(apiPathId("/api/status") != downloadId);
  assert(apiPathId("/api/unregistered") == 1 && apiPathId("/favicon.ico") == 0);

  PreviousRun run;
  run.uptime = 123456;
  run.heapFree = 30000;
  run.heapMin = 10000;
  run.heapLargest = 16384;
  run.apClients = 3;
  run.lastApiId = downloadId;
  RetainedRun retained;
  encodeRun(run, retained);
  PreviousRun restored;
  assert(!decodeRun(retained, true, restored) && restored.uptime == 0);
  assert(decodeRun(retained, false, restored));
  assert(restored.uptime == run.uptime && restored.heapFree == run.heapFree &&
         restored.heapMin == run.heapMin && restored.heapLargest == run.heapLargest &&
         restored.apClients == run.apClients && restored.lastApiId == run.lastApiId);
  for (size_t i = 0; i < RUN_BYTES; ++i) {
    RetainedRun damaged = retained;
    damaged.bytes[i] ^= 0x80;
    assert(!decodeRun(damaged, false, restored));
    assert(restored.lastApiId == downloadId);
  }
  run.lastApiId = 255;
  encodeRun(run, retained);
  assert(!decodeRun(retained, false, restored));

  size_t offset = 123;
  const size_t base = 0x7f0000, size = 0x10000;
  assert(imagePartitionOffset(base, size, base, size, offset) && offset == 0);
  assert(imagePartitionOffset(base + size - 1024, 1024, base, size, offset) && offset == size - 1024);
  assert(!imagePartitionOffset(base - 1, 1, base, size, offset));
  assert(!imagePartitionOffset(base + size, 1, base, size, offset));
  assert(!imagePartitionOffset(base + 1, size, base, size, offset));
  assert(!imagePartitionOffset(base, 0, base, size, offset));
  assert(!imagePartitionOffset(base + 1, SIZE_MAX, base, size, offset));
  puts("PASS: crash history, retained heap sample, API path IDs and coredump partition bounds");
  return 0;
}
