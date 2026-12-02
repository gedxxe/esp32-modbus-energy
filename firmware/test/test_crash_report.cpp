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

  puts("PASS: crash reset names, boot history CRC ring and ELF prefix copy");
  return 0;
}
