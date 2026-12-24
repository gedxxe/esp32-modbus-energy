// SPDX-License-Identifier: GPL-3.0-only
#pragma once
// Pure filename/retention policy. Never delete diagnostic, quarantined, or
// damaged records just because their filename begins with a day prefix.
#include "checkpoint_log.h"
#include <cstdint>
#include <cstring>

namespace fort {
constexpr uint32_t ARCHIVE_HISTORY_DAYS=31; // today plus 30 previous local days

enum class ArchiveNameKind : uint8_t { LegacyCSV, CaptureBinary };

// Exact filenames produced by saveArchive() and writeCaptureFile().
// Leading zeroes, alternate extensions, staging, and forensic copies are
// intentionally excluded. An optional leading slash matches LittleFS listings.
inline bool productionArchiveDay(const char *name,ArchiveNameKind kind,uint32_t &day){
  if(!name)return false;
  if(name[0]=='/')++name;
  const char prefix=kind==ArchiveNameKind::LegacyCSV?'d':'c';
  if(*name!=prefix)return false;
  ++name;
  if(*name<'1'||*name>'9')return false; // no zero-padded or empty day number
  uint32_t parsed=0;
  while(*name>='0'&&*name<='9'){
    const uint32_t digit=unsigned(*name-'0');
    if(parsed>(UINT32_MAX-digit)/10)return false;
    parsed=parsed*10+digit;++name;
  }
  const char *suffix=kind==ArchiveNameKind::LegacyCSV?".csv":".bin";
  if(std::strcmp(name,suffix)!=0){
    // Writer's verified backup. Never touch ".bad", ".tmp" or other variants.
    if(std::strncmp(name,suffix,std::strlen(suffix))!=0||
       std::strcmp(name+std::strlen(suffix),".bak")!=0)return false;
  }
  if(!validCaptureDayNumber(parsed))return false;
  day=parsed;return true;
}

// Deliberately return a single expiry day, never an age range. A corrupt RTC
// moving years forward cannot turn one rollover into a mass archive deletion.
inline uint32_t expiredProductionDay(uint32_t currentDay){
  if(!validCaptureDayNumber(currentDay)||currentDay<=ARCHIVE_HISTORY_DAYS)return 0;
  const uint32_t expired=currentDay-ARCHIVE_HISTORY_DAYS;
  return validCaptureDayNumber(expired)?expired:0;
}

// Only generated canonical paths are passed here (never directory entries).
// A failing removal leaves an old copy intact for review and future retries.
template<class FS,class Path>
void retireProductionCopies(FS &fs,const Path &canonical){
  if(fs.exists(canonical))fs.remove(canonical);
  const Path backup=canonical+".bak";
  if(fs.exists(backup))fs.remove(backup);
}

// A day without a record leaves the file of 31 days before it in flash. Those
// files are removed one by one, always the oldest. The number of files decides
// besides the clock: at least 62 later days are recorded, so no upload reaches
// this day any more (30 days), and a clock that is ahead cannot make it old.
constexpr unsigned LEFTOVER_KEEP_DAYS=62;
struct LeftoverDay{
  uint32_t oldest=0;
  unsigned days=0;
  void observe(const char *name,ArchiveNameKind kind){
    uint32_t day=0;
    if(!productionArchiveDay(name,kind,day))return;
    if(!oldest||day<oldest)oldest=day;
    if(std::strcmp(name+std::strlen(name)-4,".bak"))++days; // a day counts once
  }
  uint32_t expired(uint32_t today)const{
    return days>LEFTOVER_KEEP_DAYS&&validCaptureDayNumber(today)&&oldest<today-ARCHIVE_HISTORY_DAYS?oldest:0;
  }
};
// Removes at most one day of each kind. False: the folder was not read to its
// end, nothing was removed. The path functions give the canonical names.
template<class FS,class CapturePath,class CsvPath>
bool retireLeftoverDays(FS &fs,uint32_t today,CapturePath capturePath,CsvPath csvPath){
  LeftoverDay captures,windows;
  if(!fs.names([&](const char *name){
    captures.observe(name,ArchiveNameKind::CaptureBinary);
    windows.observe(name,ArchiveNameKind::LegacyCSV);
    return true;
  }))return false;
  if(const uint32_t day=captures.expired(today))retireProductionCopies(fs,capturePath(day));
  if(const uint32_t day=windows.expired(today))retireProductionCopies(fs,csvPath(day));
  return true;
}
} // namespace fort
