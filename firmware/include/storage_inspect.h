// SPDX-License-Identifier: GPL-3.0-only
#pragma once

#include <algorithm>
#include <stddef.h>
#include <stdint.h>
#include <string.h>

namespace storage {

constexpr size_t INSPECT_SECTOR_BYTES=4096;
constexpr size_t INSPECT_PREFIX_BYTES=32;
constexpr uint32_t ESP_APP_ALIGNMENT=0x10000;

struct Inspection {
  uint32_t erasedSectors=0,programmedSectors=0,firstProgrammedOffset=0;
  uint8_t block0[INSPECT_PREFIX_BYTES]={},block1[INSPECT_PREFIX_BYTES]={};
  bool littlefs=false,appImage=false;
  // Blocks 0 and 1 hold the LittleFS superblock pair. When both are fully
  // erased LittleFS has no entry point, so nothing in the partition is reachable.
  bool superblockErased=false;
  bool noSuperblock() const {return superblockErased&&programmedSectors&&!littlefs;}

  const char *looksLike() const {
    return littlefs?"littlefs":appImage?"esp_app_image":noSuperblock()?"no_superblock":
      programmedSectors?"unknown":"erased";
  }
};

// The caller owns an unmounted partition. Publish only a complete scan.
template<class Read>
bool inspectPartition(uint32_t address,uint32_t size,Read read,Inspection &report) {
  if(size<2*INSPECT_SECTOR_BYTES||size%INSPECT_SECTOR_BYTES||
     uint64_t(address)+size>uint64_t(UINT32_MAX)+1)return false;
  Inspection result;
  unsigned erasedSuperblocks=0;
  constexpr uint8_t signature[]={'l','i','t','t','l','e','f','s'};
  uint8_t sector[INSPECT_SECTOR_BYTES];
  for(uint32_t offset=0;offset<size;offset+=sizeof(sector)){
    if(!read(offset,sector,sizeof(sector)))return false;
    if(offset<2*sizeof(sector)){
      memcpy(offset?result.block1:result.block0,sector,INSPECT_PREFIX_BYTES);
      result.littlefs=result.littlefs||std::search(sector,sector+sizeof(sector),
          signature,signature+sizeof(signature))!=sector+sizeof(sector);
    }
    size_t first=0;
    while(first<sizeof(sector)&&sector[first]==0xff)++first;
    if(first==sizeof(sector)){
      ++result.erasedSectors;
      if(offset<2*sizeof(sector))++erasedSuperblocks;
      continue;
    }
    if(!result.programmedSectors)result.firstProgrammedOffset=offset+first;
    ++result.programmedSectors;
    if((address+offset)%ESP_APP_ALIGNMENT==0&&sector[0]==0xe9)result.appImage=true;
  }
  result.superblockErased=erasedSuperblocks==2;
  report=result;
  return true;
}

inline void encodeInspectPrefix(const uint8_t (&bytes)[INSPECT_PREFIX_BYTES],
                                char (&hex)[2*INSPECT_PREFIX_BYTES+1]) {
  constexpr char digits[]="0123456789abcdef";
  for(size_t i=0;i<INSPECT_PREFIX_BYTES;++i){
    hex[2*i]=digits[bytes[i]>>4];
    hex[2*i+1]=digits[bytes[i]&0x0f];
  }
  hex[2*INSPECT_PREFIX_BYTES]='\0';
}

} // namespace storage
