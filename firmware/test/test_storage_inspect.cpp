// SPDX-License-Identifier: GPL-3.0-only
#include "storage_inspect.h"
#include <assert.h>
#include <stdio.h>
#include <vector>

int main() {
  const size_t sector=storage::INSPECT_SECTOR_BYTES;
  std::vector<uint8_t> image(20*sector,0xff);
  size_t readCount=0;
  auto read=[&](size_t offset,uint8_t *bytes,size_t length){
    assert(offset==readCount++*sector&&length==sector);
    memcpy(bytes,image.data()+offset,length);
    return true;
  };
  storage::Inspection report;
  assert(storage::inspectPartition(0x610000,image.size(),read,report));
  assert(readCount==20&&report.erasedSectors==20&&report.programmedSectors==0);
  assert(strcmp(report.looksLike(),"erased")==0);
  char hex[2*storage::INSPECT_PREFIX_BYTES+1];
  storage::encodeInspectPrefix(report.block0,hex);
  assert(strlen(hex)==64&&strspn(hex,"f")==64);

  // An app header is aligned by absolute flash address, not partition offset.
  // Walk beyond 16-bit offsets and report the exact first non-FF byte.
  image[17*sector]=0xe9;
  image[19*sector+11]=0x01;
  readCount=0;
  assert(storage::inspectPartition(0x60f000,image.size(),read,report));
  assert(report.programmedSectors==2&&report.erasedSectors==18);
  assert(report.firstProgrammedOffset==17*sector);
  assert(strcmp(report.looksLike(),"esp_app_image")==0);
  readCount=0;
  assert(storage::inspectPartition(0x610000,image.size(),read,report));
  // Blocks 0 and 1 are still erased, so LittleFS cannot reach these sectors.
  assert(report.superblockErased&&report.noSuperblock());
  assert(strcmp(report.looksLike(),"no_superblock")==0);

  // Search both full metadata blocks and prefer a LittleFS signature.
  image[8]=0xa0;
  memcpy(image.data()+sector*2-8,"littlefs",8);
  readCount=0;
  assert(storage::inspectPartition(0x60f000,image.size(),read,report));
  assert(report.programmedSectors==4&&report.firstProgrammedOffset==8);
  assert(strcmp(report.looksLike(),"littlefs")==0);
  storage::encodeInspectPrefix(report.block0,hex);
  assert(strncmp(hex,"ffffffffffffffffa0ff",20)==0);
  storage::encodeInspectPrefix(report.block1,hex);
  assert(strspn(hex,"f")==64);
  memset(image.data()+sector*2-8,0xff,8);
  memcpy(image.data()+24,"littlefs",8);
  readCount=0;
  assert(storage::inspectPartition(0x610000,image.size(),read,report));
  assert(strcmp(report.looksLike(),"littlefs")==0);
  storage::encodeInspectPrefix(report.block0,hex);
  assert(strcmp(hex+48,"6c6974746c656673")==0);

  auto fail=[&](size_t offset,uint8_t *bytes,size_t length){
    return offset!=sector&&read(offset,bytes,length);
  };
  readCount=0;
  assert(!storage::inspectPartition(0x610000,image.size(),fail,report));
  assert(readCount==1&&report.programmedSectors==3);
  readCount=0;
  assert(!storage::inspectPartition(0xfffff000,2*sector,read,report));
  assert(!storage::inspectPartition(0x610000,2*sector-1,read,report));
  assert(readCount==0);
  assert(storage::inspectPartition(0xffffe000,2*sector,read,report));
  assert(readCount==2);
  {
    // Field layout read from a station on 2026-12-02: 480 sectors, only sector 95 programmed.
    std::vector<uint8_t> field(480*sector,0xff);
    uint32_t seed=0x2545f491u;
    for(size_t i=95*sector;i<96*sector;++i){seed=seed*1103515245u+12345u;field[i]=uint8_t(seed>>24)|1u;}
    auto readField=[&](size_t offset,uint8_t *bytes,size_t length){memcpy(bytes,field.data()+offset,length);return true;};
    storage::Inspection fieldReport;
    assert(storage::inspectPartition(0x610000,field.size(),readField,fieldReport));
    assert(fieldReport.erasedSectors==479&&fieldReport.programmedSectors==1);
    assert(fieldReport.firstProgrammedOffset==0x5f000);
    assert(fieldReport.superblockErased&&strcmp(fieldReport.looksLike(),"no_superblock")==0);
    // One programmed byte in block 1 means a superblock may exist: not no_superblock.
    field[sector+100]=0x00;
    assert(storage::inspectPartition(0x610000,field.size(),readField,fieldReport));
    assert(!fieldReport.superblockErased&&strcmp(fieldReport.looksLike(),"unknown")==0);
  }
  puts("PASS: storage inspection counts full sectors, encodes prefixes, classifies signatures, and rejects read errors and wrapped geometry");
}
