// SPDX-License-Identifier: GPL-3.0-only
#include "storage_probe.h"

#include <algorithm>
#include <cassert>
#include <cstdio>
#include <cstring>

int main() {
  // Exercise one complete chunk, a second complete chunk, and a short tail.
  uint8_t bytes[2049];
  std::fill_n(bytes, sizeof(bytes), 0xff);
  size_t failAt=sizeof(bytes);
  size_t nextOffset=0;
  const auto read=[&](size_t offset,uint8_t *out,size_t length) {
    assert(offset==nextOffset&&length>0&&length<=sizeof(bytes)-offset);
    nextOffset=offset+length;
    if(offset==failAt)return false;
    std::memcpy(out,bytes+offset,length);
    return true;
  };
  const auto probe=[&]() {
    nextOffset=0;
    return storage::probeErasedPartition(sizeof(bytes),read);
  };
  assert(probe()==storage::ErasedProbe::Blank&&nextOffset==sizeof(bytes));
  for(size_t i=0;i<sizeof(bytes);++i){
    bytes[i]=0xfe;
    assert(probe()==storage::ErasedProbe::ContainsData);
    bytes[i]=0xff;
  }
  failAt=0;
  assert(probe()==storage::ErasedProbe::ReadFailed);
  failAt=2048;
  assert(probe()==storage::ErasedProbe::ReadFailed);
  assert(storage::probeErasedPartition(0,read)==storage::ErasedProbe::ReadFailed);

  assert(storage::failedMountProbe("mount_probe_failed"));
  assert(!storage::failedMountProbe("not_requested"));
  assert(!storage::failedMountProbe("format_failed"));
  assert(storage::formatEligible("mount_probe_failed",false));
  assert(storage::formatEligible("not_requested",true));
  assert(!storage::formatEligible("not_requested",false));
  assert(!storage::formatEligible("format_failed",true));
  assert(!storage::formatEligible("formatted_reboot_required",true));
  assert(!storage::failedMountProbe("probe_ok_reboot_required"));
  assert(!storage::failedMountProbe("formatted_reboot_required"));
  std::puts("Storage probe and format eligibility tests passed.");
}
