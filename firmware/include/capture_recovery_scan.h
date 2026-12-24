// SPDX-License-Identifier: GPL-3.0-only
#pragma once
#include "archive_retention.h"
#include <cstdint>

namespace fort {
// The newest 64 days of the archive in any order of the directory. Only
// latestCaptureDay() reads them, to find the newest usable day. Older days are
// left out and stay in flash. A scan that ends at MaxEntries names is
// incomplete, because a newer day can stand behind them.
struct CaptureRecoveryIndex {
  static constexpr unsigned MaxEntries=4096;
  static constexpr unsigned MaxDays=64;
  uint32_t days[MaxDays]{};
  unsigned count=0,inspected=0;
  bool complete=true;
  bool observe(const char *name){
    if(inspected>=MaxEntries){complete=false;return false;}
    ++inspected;
    uint32_t day=0;
    if(!productionArchiveDay(name,ArchiveNameKind::CaptureBinary,day))return true;
    for(unsigned i=0;i<count;++i)if(days[i]==day)return true;
    unsigned pos=0;
    while(pos<count&&days[pos]>day)++pos;
    if(pos>=MaxDays)return true;
    if(count<MaxDays)++count;
    for(unsigned i=count-1;i>pos;--i)days[i]=days[i-1];
    days[pos]=day;
    return true;
  }
};
// Failed: the lock was busy or the folder could not be read to its end. That
// can pass. Limit: MaxEntries names were not enough, and a repeat ends the same way.
enum class CaptureScan:uint8_t{Complete,Failed,Limit};
template<class FS,class Pause>
CaptureScan scanCaptureDays(FS &fs,CaptureRecoveryIndex &index,Pause pause){
  const bool whole=fs.names([&](const char *name){
    if(!index.observe(name))return false;
    if((index.inspected&31u)==0)pause();
    return true;
  });
  if(!index.complete)return CaptureScan::Limit;
  index.complete=whole;
  return whole?CaptureScan::Complete:CaptureScan::Failed;
}
// Result of the last scan and the time of the next one. Until a scan is
// complete, no checkpoint file is written and the day does not change. One task
// owns this object and the scan, so two scans never run at the same time.
struct CaptureScanState {
  static constexpr uint32_t REPEAT_MS=5000;
  CaptureScan result=CaptureScan::Complete;
  uint32_t finishedMs=0;
  bool complete()const{return result==CaptureScan::Complete;}
  void finish(CaptureScan value,uint32_t now){result=value;finishedMs=now;}
  bool due(uint32_t now,bool captureNear)const{
    return result==CaptureScan::Failed&&!captureNear&&uint32_t(now-finishedMs)>=REPEAT_MS;
  }
};
} // namespace fort
