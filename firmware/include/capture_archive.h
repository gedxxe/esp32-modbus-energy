// SPDX-License-Identifier: GPL-3.0-only
#pragma once
#include "checkpoint_log.h"
#include "recovery.h"
#include "iot_archive_path.h"
namespace fort {
// Never truncate a damaged /capture.pending. Preserve its bytes for offline
// recovery and root-cause analysis. Fail closed if rename or space is exhausted.
template<class FS,class Path>
bool preserveCorruptCaptureStaging(FS &fs,const Path &pending){
  if(!fs.exists(pending))return true;
  const char *suffixes[]={".bad",".bad2",".bad3",".bad4",".bad5",
                          ".bad6",".bad7",".bad8",".bad9"};
  for(const char *suffix:suffixes){
    const Path quarantine=pending+suffix;
    if(fs.exists(quarantine))continue;
    return fs.rename(pending,quarantine);
  }
  return false;
}
inline bool captureExtends(const CaptureDay &next,const CaptureDay &previous){
  if(next.number!=previous.number)return false;
  for(unsigned i=0;i<CAPTURE_COUNT;++i){
    const auto &old=previous.points[i];const auto &point=next.points[i];
    if(old.status==CAPTURE_MISSED&&point.status!=CAPTURE_MISSED)return false;
    if(old.status!=CAPTURE_RECORDED)continue;
    if(point.status!=CAPTURE_RECORDED||point.raw!=old.raw||point.energy!=old.energy||
       point.startedUTC!=old.startedUTC||point.capturedUTC!=old.capturedUTC||
       point.generation!=old.generation||!sameCaptureSource(point.source,old.source))return false;
  }
  return true;
}
// Caller owns the filesystem lock. Existing newer or conflicting immutable
// points must never be replaced by an older orphaned staging file.
template<class FS,class Path,class Reader>
bool promoteCapture(FS &fs,const Path &temp,const Path &path,const Path &backup,
                    const CaptureDay &staged,Reader read){
  CaptureDay existing;bool covered=false;
  if(!fileValid(read(temp,existing))||existing.number!=staged.number||existing.revision!=staged.revision||
     existing.generation!=staged.generation||!captureExtends(existing,staged)||!captureExtends(staged,existing))return false;
  for(const Path &candidate:{path,backup}){
    const auto state=read(candidate,existing);
    if(fileUnreadable(state))return false; // it may hold a newer capture
    if(!fileValid(state)||existing.number!=staged.number)continue;
    if(newerCaptureDay(existing,staged)){
      if(!captureExtends(existing,staged))return false;
      covered=true;
    }else{
      if(!captureExtends(staged,existing))return false;
      if(!newerCaptureDay(staged,existing)){
        if(!captureExtends(existing,staged))return false;
        covered=true;
      }
    }
  }
  if(covered)return !fs.exists(temp)||fs.remove(temp);
  return installVerifiedArchive(fs,temp,path,backup,[&](const Path &candidate){
    // A readable file of another day keeps the quarantine rule below.
    CaptureDay value;const auto state=read(candidate,value);
    return fileValid(state)&&value.number!=staged.number?damagedResult(state):state;
  });
}
// Newest valid copy of one archived day. Unreadable: ask again, the day may be
// complete. Invalid: read completely, and no copy is usable.
template<class FS>
FileRead readCaptureArchive(FS &fs,uint32_t day,uint8_t (&bytes)[CAPTURE_RECORD_SIZE],CaptureDay &out){
  bool found=false,damaged=false;
  for(bool backup:{false,true}){
    char path[40]={};
    if(!iot::archivePath(day,backup,path,sizeof(path)))return FileRead::Invalid;
    CaptureDay candidate;
    const FileRead result=readArchiveFile(fs,FilePath(path),bytes,[](size_t size){return captureRecordSize(size);},
      [&](const uint8_t *data,size_t size){return decodeCaptureDay(data,size,candidate)&&candidate.number==day;});
    if(result==FileRead::Unreadable)return result;
    if(result==FileRead::Invalid)damaged=true;
    if(result==FileRead::Valid&&(!found||newerCaptureDay(candidate,out))){out=candidate;found=true;}
  }
  return found?FileRead::Valid:damaged?FileRead::Invalid:FileRead::Absent;
}
// The same, including a staging file that a power cut left behind.
template<class FS>
FileRead readCaptureCopies(FS &fs,uint32_t day,uint8_t (&bytes)[CAPTURE_RECORD_SIZE],CaptureDay &staged,CaptureDay &out){
  const FileRead archived=readCaptureArchive(fs,day,bytes,out);
  if(archived==FileRead::Unreadable)return archived;
  const FileRead pending=readArchiveFile(fs,FilePath("/capture.pending"),bytes,[](size_t size){return captureRecordSize(size);},
    [&](const uint8_t *data,size_t size){return decodeCaptureDay(data,size,staged);});
  if(pending==FileRead::Unreadable)return pending;
  if(pending!=FileRead::Valid||staged.number!=day||(archived==FileRead::Valid&&!newerCaptureDay(staged,out)))return archived;
  out=staged;return FileRead::Valid;
}
// Newest archived day at boot, `days` sorted newest first. An unreadable day
// ends the search, so that an older one cannot take its place.
template<class Read>
FileRead latestCaptureDay(const uint32_t *days,unsigned count,Read read,CaptureDay &out,uint32_t &day){
  for(unsigned i=0;i<count;++i){
    day=days[i];
    const FileRead result=read(day,out);
    if(result==FileRead::Valid||result==FileRead::Unreadable)return result;
  }
  day=0;return FileRead::Absent;
}
// Continue `number` from its archived copy, or start it empty. False: the copy
// could not be read and nothing was changed. An empty day in its place could
// never replace the file, and would later block the change of day.
inline bool openCaptureDay(CaptureTracker &log,uint32_t number,FileRead read,const CaptureDay &saved){
  if(read==FileRead::Unreadable)return false;
  if(log.day.number!=number){
    if(read==FileRead::Valid)log.restore(saved);else log.newDay(number);
  }else if(read==FileRead::Valid&&newerCaptureDay(saved,log.day)&&captureExtends(saved,log.day))log.restore(saved);
  return true;
}
} // namespace fort
