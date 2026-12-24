// SPDX-License-Identifier: GPL-3.0-only
#pragma once
// SNTP answers carry no proof. Without a usable DS3231 one false answer decides
// the hour of a record, and a false day later than today stops the recording,
// because no clock may go back before a stored day (C4). An answer is therefore
// compared with what the station already knows. No single witness has the last
// word: the station, the time server and the website can each be the wrong one.
#include "build_clock.h"
#include "clock_source.h"

namespace fort {
// A clock that ran on by itself for 72 hours is off by seconds. The rest is room
// for a DS3231 that drifted for months.
constexpr int64_t NTP_STEP_LIMIT_SECONDS=120;
// The heartbeat answer comes over TLS. Its age and the network add some seconds.
constexpr int64_t NTP_WEBSITE_LIMIT_SECONDS=60;
// Two answers say the same. lwIP waits 15 s for an answer, so one can be that late.
constexpr int64_t NTP_EQUAL_LIMIT_SECONDS=20;
// An answer that nothing supports counts when a later one says the same. Less
// than an hour, so that a right station loses one full hour at most.
constexpr uint64_t NTP_CONFIRM_MS=50ULL*60*1000;
// A time that had a second witness gives way later: a crystal does not jump.
constexpr uint64_t NTP_OVERRULE_MS=6ULL*60*60*1000;
// Until an answer is confirmed the station asks again after this time.
constexpr uint64_t NTP_ASK_AGAIN_MS=10ULL*60*1000;
// The first clock after a start may be this much later than the newest record.
constexpr uint32_t NTP_FIRST_ANSWER_DAYS=31;
// Only against broken servers: ten years after the build is not a date.
constexpr uint32_t NTP_FIRST_ANSWER_MAX_UTC=BUILD_DATE_FLOOR_UTC+3653UL*86400;

// The last time that was used for records in this run, from any source.
struct ClockReference {
  uint32_t utc;uint64_t atMs;
  explicit ClockReference(uint32_t time=0,uint64_t at=0):utc(time),atMs(at){}
  bool usable(uint64_t now)const{return utc&&now>=atMs&&now-atMs<NTP_MAX_AGE_MS;}
  int64_t at(uint64_t now)const{return int64_t(utc)+int64_t((now-atMs)/1000);}
};
// `skew` is website minus station, measured with the present clock setting.
struct WebsiteTime {
  bool known;int64_t skew;uint64_t ageMs;
  explicit WebsiteTime(bool isKnown=false,int64_t difference=0,uint64_t age=0):known(isKnown),skew(difference),ageMs(age){}
  bool confirmsStation()const{return known&&skew>=-NTP_WEBSITE_LIMIT_SECONDS&&skew<=NTP_WEBSITE_LIMIT_SECONDS;}
};
inline bool within(int64_t a,int64_t b,int64_t limit){return a-b>=-limit&&a-b<=limit;}

// Decides on each new answer once. `used` is the answer that gives the time.
class NtpFilter {
 public:
  bool take(const NtpSync &answer,uint64_t now,const ClockReference &station,uint32_t recordedDay,
            uint32_t offset,const WebsiteTime &website,NtpSync &used){
    if(now<answer.receivedMs)return false; // carried over a restart, valid within a second
    decided_=answer.receivedMs;good_=false;
    if(answer.utc>=BUILD_DATE_FLOOR_UTC&&answer.utc<NTP_FIRST_ANSWER_MAX_UTC){
      const int64_t heard=at(answer,now);
      const bool equal=first_.utc&&within(heard,at(first_,now),NTP_EQUAL_LIMIT_SECONDS);
      // An answer carried over a restart is no news: it must not end the wait of another one.
      if(!equal&&!(answer.priorAgeMs&&first_.utc))first_=answer;
      const int64_t since=equal?heardAt(answer)-heardAt(first_):0;
      bool repeated=since>=int64_t(NTP_CONFIRM_MS);
      if(!station.usable(now)){
        const uint64_t day=(uint64_t(answer.utc)+offset)/86400;
        good_=repeated||!recordedDay||day<=uint64_t(recordedDay)+NTP_FIRST_ANSWER_DAYS;
        if(good_)confirmed_=repeated;
      }else{
        const bool step=!within(heard,station.at(now),NTP_STEP_LIMIT_SECONDS);
        if(step&&confirmed_)repeated=since>=int64_t(NTP_OVERRULE_MS);
        const bool agrees=website.known&&within(heard,station.at(now)+website.skew,NTP_WEBSITE_LIMIT_SECONDS);
        // The website can be wrong too. Only when it agrees with the station is
        // a repeated answer still refused.
        // A crystal does not creep: a confirmed clock takes only equal answers at once.
        const bool near=!step&&(!confirmed_||within(heard,at(used,now),NTP_EQUAL_LIMIT_SECONDS));
        good_=agrees||(near&&!website.known)||(!step&&!used.utc)||(repeated&&!website.confirmsStation());
        if(good_)confirmed_=agrees||repeated||(confirmed_&&!step);
      }
      if(good_)used=answer;
    }
    // A false server must not run out the clock that the website confirms.
    if(!good_&&station.usable(now)&&website.confirmsStation()&&website.ageMs<NTP_REPAIR_MAX_AGE_MS)
      keep(used,station,now);
    return good_;
  }
  // The answer that waits for its repetition. A controlled restart keeps it (ntp_carry.h):
  // a station that changes its path every 10 minutes would never confirm one.
  const NtpSync &candidate()const{return first_;}
  void resume(const NtpSync &first){first_=first;}
  uint64_t last()const{return decided_;}
  // The time in use has a second witness: the website or a later equal answer.
  bool confirmed()const{return confirmed_;}
  bool askAgain()const{return decided_&&(!good_||!confirmed_);}

 private:
  static int64_t at(const NtpSync &sync,uint64_t now){return int64_t(sync.utc)+(int64_t(now)-int64_t(sync.receivedMs))/1000;}
  static int64_t heardAt(const NtpSync &sync){return int64_t(sync.receivedMs)-int64_t(sync.priorAgeMs);}
  // Whole seconds, so that the clock keeps its phase however often this runs.
  static void keep(NtpSync &used,const ClockReference &station,uint64_t now){
    if(used.utc&&now>=used.receivedMs&&used.ageMs(now)<NTP_MAX_AGE_MS&&
       within(at(used,now),station.at(now),NTP_WEBSITE_LIMIT_SECONDS)){
      const uint64_t seconds=(now-used.receivedMs)/1000;
      used.utc+=uint32_t(seconds);used.receivedMs+=seconds*1000;
    }else{used.utc=uint32_t(station.at(now));used.receivedMs=now;}
    used.priorAgeMs=0;
  }
  uint64_t decided_=0;
  bool good_=false,confirmed_=false;
  NtpSync first_{}; // of a row of equal answers
};
// Without a new start lwIP asks again after hours only. Without any answer it repeats by itself.
inline bool ntpAskAgainDue(bool wanted,uint64_t startedMs,uint64_t lastAnswerMs,uint64_t now){
  return wanted&&lastAnswerMs>=startedMs&&now>=lastAnswerMs+NTP_ASK_AGAIN_MS;
}
} // namespace fort
