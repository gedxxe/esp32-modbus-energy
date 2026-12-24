// SPDX-License-Identifier: GPL-3.0-only
#pragma once
#include "checkpoint_log.h"
#include "recovery.h"
#include "iot_archive_path.h"
namespace fort {
// Never truncate a damaged /capture.pending. Preserve its bytes for offline
// recovery and root-cause analysis. Fail closed if the rename fails.
template<class FS,class Path>
bool preserveCorruptCaptureStaging(FS &fs,const Path &pending){
  return !fs.exists(pending)||setAside(fs,pending);
}
inline bool captureExtends(const CaptureDay &next,const CaptureDay &previous){
  if(next.number!=previous.number)return false;
  for(unsigned i=0;i<CAPTURE_COUNT;++i){
    const auto &old=previous.points[i];const auto &point=next.points[i];
    if(old.status==CAPTURE_MISSED&&point.status==CAPTURE_WAITING)return false; // a real reading may replace it
    if(old.status!=CAPTURE_RECORDED)continue;
    if(point.status!=CAPTURE_RECORDED||point.raw!=old.raw||point.energy!=old.energy||
       point.startedUTC!=old.startedUTC||point.capturedUTC!=old.capturedUTC||
       point.generation!=old.generation||!sameCaptureSource(point.source,old.source))return false;
  }
  return true;
}
// Two valid copies of one day can disagree: a start that could not read the file
// went on from an older copy. Then neither replaces the other, and the staging
// file would block every later write. Take over what the archive holds, but a
// reading in `day` stays where the archive only says that it was missed. True:
// `day` was changed, extends `archived` and is newer.
inline bool joinCaptureDay(CaptureDay &day,const CaptureDay &archived){
  if(day.number!=archived.number)return false;
  // Nothing to do when `day` can replace the archive or both hold the same.
  if(captureExtends(day,archived)&&(newerCaptureDay(day,archived)||captureExtends(archived,day)))return false;
  for(unsigned i=0;i<CAPTURE_COUNT;++i)
    if(archived.points[i].status==CAPTURE_RECORDED||(archived.points[i].status==CAPTURE_MISSED&&day.points[i].status!=CAPTURE_RECORDED))
      day.points[i]=archived.points[i];
  if(int32_t(archived.revision-day.revision)>0)day.revision=archived.revision;
  if(int32_t(archived.generation-day.generation)>0)day.generation=archived.generation;
  ++day.revision;if(++day.generation==0)day.generation=1;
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
// Joins `day` with its valid archive file. Its own frame: the copy must not lie
// below the promotion. False: the file cannot be read now.
template<class FS>
__attribute__((noinline)) bool joinArchivedCapture(FS &fs,CaptureDay &day,uint8_t (&bytes)[CAPTURE_RECORD_SIZE],bool &changed){
  CaptureDay archived;
  const FileRead result=readCaptureArchive(fs,day.number,bytes,archived);
  changed=result==FileRead::Valid&&joinCaptureDay(day,archived);
  return result!=FileRead::Unreadable;
}
// Store one day over the staging file. `day` also gets the points that only the
// flash holds. The caller owns the lock and the buffers. False: try again.
template<class FS>
bool storeCapture(FS &fs,CaptureDay &day,CaptureDay &staged,uint8_t (&bytes)[CAPTURE_RECORD_SIZE],uint8_t (&verify)[CAPTURE_RECORD_SIZE]){
  const FilePath temp("/capture.pending");
  const auto read=[&](const FilePath &path,CaptureDay &out){
    return readArchiveFile(fs,path,verify,[](size_t size){return captureRecordSize(size);},
      [&](const uint8_t *data,size_t size){return decodeCaptureDay(data,size,out);});};
  const auto promote=[&](const CaptureDay &value){
    char path[40]={};
    if(!iot::archivePath(value.number,false,path,sizeof(path)))return false;
    return promoteCapture(fs,temp,FilePath(path),FilePath(path)+".bak",value,read);};
  const auto write=[&](const CaptureDay &value){
    encodeCaptureDay(value,bytes);return writeChecked(fs,temp,bytes,verify,sizeof(bytes));};
  bool changed=false;
  // Rescue a fully flushed staging record before opening that name with truncation.
  const FileRead stagedRead=read(temp,staged);
  if(stagedRead==FileRead::Unreadable)return false; // it may be good, try again
  // Corrupt staging may contain partial measurements from a brownout.
  // Preserve it before opening the same name with truncation.
  if(stagedRead==FileRead::Invalid&&!preserveCorruptCaptureStaging(fs,temp))return false;
  if(stagedRead==FileRead::Valid){
    if(staged.number>day.number)return false;
    joinCaptureDay(day,staged);
    if(!joinArchivedCapture(fs,staged,verify,changed))return false;
    // Staging and archive disagree. Keep the staged bytes and store what both hold.
    if(changed&&(!setAside(fs,temp)||!write(staged)))return false;
    if(!promote(staged))return false;
  }
  return joinArchivedCapture(fs,day,verify,changed)&&write(day)&&promote(day);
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
  }else if(read==FileRead::Valid){
    if(newerCaptureDay(saved,log.day)&&captureExtends(saved,log.day))log.restore(saved);
    else if(joinCaptureDay(log.day,saved))log.continuous=false;
  }
  return true;
}
// The newest archived day was found only after the start, and the station may
// have recorded since then. `keep` stores the current day before a later one
// takes its place. False: it could not, and nothing was changed.
template<class Keep>
bool adoptLatestCapture(CaptureTracker &log,FileRead latest,const CaptureDay &archived,Keep keep){
  if(latest!=FileRead::Valid||archived.number<log.day.number)return true;
  if(archived.number>log.day.number&&log.day.number&&!keep())return false;
  return openCaptureDay(log,archived.number,latest,archived);
}
} // namespace fort
