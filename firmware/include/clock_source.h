// SPDX-License-Identifier: GPL-3.0-only
#pragma once
#include "clock_guard.h"

namespace fort {
constexpr const char *NTP_SERVERS[]={"pool.ntp.org","time.google.com","time.cloudflare.com"};
// The last NTP answer runs on with esp_timer, which counts the crystal. At an
// assumed 40 ppm that is about 10 s in 72 h; the drift was not measured.
constexpr uint64_t NTP_MAX_AGE_MS=72ULL*60*60*1000;
// The DS3231 is written only from a younger answer.
constexpr uint64_t NTP_REPAIR_MAX_AGE_MS=6ULL*60*60*1000;
constexpr uint32_t SYSTEM_CLOCK_REFRESH_MS=5UL*60*1000;
constexpr uint32_t CLOCK_SNAPSHOT_MAX_AGE_MS=5000;

enum class ClockSource : uint8_t { NONE, RTC, NTP };
inline const char *clockSourceName(ClockSource source){
  return source==ClockSource::RTC?"rtc":source==ClockSource::NTP?"ntp":"none";
}
struct NtpSync {
  uint64_t receivedMs=0;
  uint32_t utc=0;
  // Age of the real NTP answer when this sample was carried over a controlled
  // restart (ntp_carry.h); 0 for an answer received in this run.
  uint32_t priorAgeMs=0;

  uint64_t ageMs(uint64_t now)const{return (now>receivedMs?now-receivedMs:0)+priorAgeMs;}
  bool read(uint64_t now,uint32_t offset,uint32_t retainedDay,uint32_t &result)const{
    if(!validClockEpoch(utc,offset)||now<receivedMs||ageMs(now)>=NTP_MAX_AGE_MS)return false;
    const uint32_t extrapolated=utc+uint32_t((now-receivedMs)/1000);
    if(!protectsRecordedDay(extrapolated,offset,retainedDay))return false;
    result=extrapolated;
    return true;
  }
};
inline ClockSource selectClock(bool rtcAccepted,bool ntpAccepted){
  return rtcAccepted?ClockSource::RTC:ntpAccepted?ClockSource::NTP:ClockSource::NONE;
}
inline bool canRepairRtc(bool present,bool rtcReadable,bool attempted,
                         uint32_t ntpUTC,uint32_t offset,uint32_t retainedDay){
  return present&&!rtcReadable&&!attempted&&protectsRecordedDay(ntpUTC,offset,retainedDay);
}
// The DS3231 then rules the clock for months, so only a young answer received
// in this run may be written into it, never one carried over a restart.
inline bool canRepairRtcFrom(const NtpSync &sync,uint64_t now,bool present,bool rtcReadable,bool attempted,
                             uint32_t ntpUTC,uint32_t offset,uint32_t retainedDay){
  return sync.priorAgeMs==0&&sync.ageMs(now)<NTP_REPAIR_MAX_AGE_MS&&
         canRepairRtc(present,rtcReadable,attempted,ntpUTC,offset,retainedDay);
}
// The clock went on with the elapsed time, also from one source to the other.
// More than two seconds away, or backwards, is a jump.
inline bool clockContinues(uint32_t before,uint32_t now,uint32_t elapsedMs){
  const int64_t delta=int64_t(now)-int64_t(before),error=delta-int64_t(elapsedMs/1000);
  return delta>=0&&error>=-2&&error<=2;
}
// Another source that shows the same time, two seconds more or less, is no new
// time. A break without any clock is none either: the clock that returns is
// compared with the last known time. Without this a DS3231 with a loose wire
// starts the uploads again at every change, and nothing stored gets out.
inline bool sameTime(ClockSource next,uint32_t before,uint32_t now,uint32_t elapsedMs){
  const int64_t error=int64_t(now)-int64_t(before)-int64_t(elapsedMs/1000);
  return before&&(next==ClockSource::NONE||(error>=-2&&error<=2));
}
// The revision counts new times. It ends the measured difference to the
// website, a live lease and the record that waits for its turn.
inline bool updateClockSource(ClockSource &current,ClockSource next,uint32_t &revision,bool same=false){
  if(current==next)return false;
  current=next;
  if(!same)++revision;
  return true;
}
} // namespace fort
