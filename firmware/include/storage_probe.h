// SPDX-License-Identifier: GPL-3.0-only
#pragma once

#include <stddef.h>
#include <stdint.h>
#include <string.h>

namespace storage {

constexpr char PARTITION_LABEL[]="spiffs";
constexpr char MOUNT_PROBE_FAILED[]="mount_probe_failed";

enum class ErasedProbe { Blank, ContainsData, ReadFailed };

// A reader returns true only after filling the complete requested range.
template<class Read>
ErasedProbe probeErasedPartition(size_t size,Read read) {
  if(!size)return ErasedProbe::ReadFailed;
  uint8_t chunk[1024];
  for(size_t offset=0;offset<size;){
    const size_t remaining=size-offset;
    const size_t length=remaining<sizeof(chunk)?remaining:sizeof(chunk);
    if(!read(offset,chunk,length))return ErasedProbe::ReadFailed;
    for(size_t i=0;i<length;++i)if(chunk[i]!=0xff)return ErasedProbe::ContainsData;
    offset+=length;
  }
  return ErasedProbe::Blank;
}

inline bool failedMountProbe(const char *result) {
  return strcmp(result,MOUNT_PROBE_FAILED)==0;
}

// Format needs a failed retry probe in this boot, or a boot inspection that found
// no LittleFS superblock (nothing reachable) before any retry or format ran.
inline bool formatEligible(const char *retryResult,bool bootNoSuperblock) {
  return failedMountProbe(retryResult)||(bootNoSuperblock&&strcmp(retryResult,"not_requested")==0);
}

} // namespace storage
