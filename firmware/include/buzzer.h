// SPDX-License-Identifier: GPL-3.0-only
#pragma once
#include <stddef.h>
#include <stdint.h>

namespace fort {
struct BuzzerNote {uint16_t hz,ms;};
constexpr BuzzerNote STARTUP_NOTES[]={
  {523,140},{0,45},{659,140},{0,45},{784,185},{0,55},{1047,175},{0,65},{784,100}
};
constexpr BuzzerNote ALARM_NOTES[]={
  {880,180},{0,110},{1320,210},{0,9500}
};
constexpr uint8_t BUZZER_PWM_BITS=8;
// Owner-confirmed 2026-12-02: the three-pin buzzer module is LOW-level
// triggered (its driver transistor conducts while IN is LOW). Silence is
// therefore a steady HIGH, and the PWM output is inverted so that duty 0
// holds the line HIGH. A non-inverted LOW idle keeps the module sounding.
constexpr bool BUZZER_ACTIVE_LOW=true;
// Logic level that keeps the module silent: 1 = HIGH, 0 = LOW.
constexpr uint8_t buzzerSilentLevel(bool activeLow=BUZZER_ACTIVE_LOW){return activeLow?1:0;}

inline uint16_t buzzerNoteAt(const BuzzerNote *notes,size_t count,uint32_t elapsed){
  for(size_t i=0;i<count;++i){
    if(elapsed<notes[i].ms)return notes[i].hz;
    elapsed-=notes[i].ms;
  }
  return 0;
}
template<size_t Count>
constexpr uint32_t buzzerPeriod(const BuzzerNote (&notes)[Count],size_t at=0){
  return at==Count?0:notes[at].ms+buzzerPeriod(notes,at+1);
}
class BuzzerSequence {
 public:
  uint16_t poll(uint32_t now,bool settingsLoaded,bool startupSound,bool muted,bool alarm){
    if(settingsLoaded&&!startupHandled){
      startupHandled=true;startupActive=startupSound&&!muted;startupAt=now;
    }
    if(muted||alarm||uint32_t(now-startupAt)>=buzzerPeriod(STARTUP_NOTES))startupActive=false;
    if(muted||!alarm)alarmActive=false;
    else if(!alarmActive){alarmActive=true;alarmAt=now;}
    if(alarmActive){
      constexpr uint32_t period=buzzerPeriod(ALARM_NOTES);
      const uint32_t elapsed=now-alarmAt;
      alarmAt+=elapsed-elapsed%period;
      return buzzerNoteAt(ALARM_NOTES,sizeof(ALARM_NOTES)/sizeof(ALARM_NOTES[0]),elapsed%period);
    }
    return startupActive?buzzerNoteAt(STARTUP_NOTES,sizeof(STARTUP_NOTES)/sizeof(STARTUP_NOTES[0]),now-startupAt):0;
  }
 private:
  bool startupHandled=false,startupActive=false,alarmActive=false;
  uint32_t startupAt=0,alarmAt=0;
};
} // namespace fort
