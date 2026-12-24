#pragma once
#include <stdint.h>

namespace fort {
// Compares a valid energy reading with the last accepted one. A counter that
// goes down is accepted and breaks the interval. An increase above the plant
// limit is refused. One wrong low reading, or another meter behind the same
// address, would make every later correct reading such an increase for hours,
// so readings that agree with each other become the new base. A reading that
// continues the counter from just before a fall is accepted at once, because the
// window of a checkpoint is shorter than the confirmation.
struct EnergyGate {
  enum Verdict : uint8_t { ACCEPT, DECREASED, JUMP, REBASED };
  static constexpr double LIMIT_KW=100000.0;       // 100 MW
  static constexpr uint32_t CONFIRM_MS=10000;      // refused readings must agree this long
  static constexpr uint32_t CONFIRM_GAP_MS=15000;  // as MAX_GAP of the tracker
  static constexpr uint8_t CONFIRM_COUNT=3;
  bool known=false;

  void reset(){known=false;fell_=false;count_=0;}
  // `resolution` is one counter step in primary kWh. An accepted reading is the new base.
  Verdict judge(uint32_t raw,double kwh,double resolution,uint32_t now){
    Verdict verdict=ACCEPT;
    if(fell_&&uint32_t(now-beforeFall_.at)>CONFIRM_GAP_MS)fell_=false;
    if(known&&raw<base_.raw){
      if(!fell_)beforeFall_=base_;
      fell_=true;verdict=DECREASED;
    }else if(fell_&&raw>=beforeFall_.raw&&plausible(beforeFall_,kwh,resolution,now)){
      fell_=false;verdict=REBASED;
    }else if(known&&!plausible(base_,kwh,resolution,now)){
      const bool agrees=count_&&raw>=refused_.raw&&uint32_t(now-refused_.at)<=CONFIRM_GAP_MS&&
        plausible(refused_,kwh,resolution,now);
      if(!agrees){count_=0;firstRefused_=now;}
      if(count_<CONFIRM_COUNT)++count_;
      refused_={raw,now,kwh};
      if(count_<CONFIRM_COUNT||uint32_t(now-firstRefused_)<CONFIRM_MS)return JUMP;
      verdict=REBASED;
    }
    base_={raw,now,kwh};known=true;count_=0;
    return verdict;
  }
 private:
  struct Point { uint32_t raw,at; double kwh; };
  static bool plausible(const Point &from,double kwh,double resolution,uint32_t now){
    if(now==from.at)return true;
    return kwh-from.kwh<=LIMIT_KW*uint32_t(now-from.at)/3600000.0+2*resolution;
  }
  Point base_{0,0,0},refused_{0,0,0},beforeFall_{0,0,0};
  uint32_t firstRefused_=0;
  uint8_t count_=0;
  bool fell_=false;
};
}
