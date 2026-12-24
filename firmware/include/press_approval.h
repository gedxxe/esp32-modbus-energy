// SPDX-License-Identifier: GPL-3.0-only
#pragma once
#include <stdint.h>

namespace fort {
// A question on the OLED that only a person at the unit can answer. A request over
// the network opens it, a short press of USER says yes. A long press, the end of the
// time, a changed subject or a restart says no.
class PressApproval {
 public:
  // Nobody can read the question faster than READ_MS. A press that began before that
  // was meant for the page that the screen showed before.
  static constexpr uint32_t ANSWER_MS=60000,READ_MS=2000,QUIET_MS=100;
  enum Answer:uint8_t { NONE, YES, NO };

  // The subject is a number that is never 0 and changes with the thing to approve.
  // An open question is not replaced and its time is not extended.
  bool ask(uint32_t now,uint32_t subject){
    if(state!=IDLE||!subject)return false;
    state=ASKED;started=now;asked=subject;wasPressed=false;
    return true;
  }
  bool open()const{return state==ASKED||state==SHOWN||state==READY;}
  // Still true after the answer until the button rests, so that the end of a press
  // does not also change the page or mute the alarm.
  bool holdsButton()const{return state!=IDLE;}
  uint32_t secondsLeft(uint32_t now)const{
    const uint32_t age=now-started;
    return open()&&age<ANSWER_MS?(ANSWER_MS-age+999)/1000:0;
  }
  // The time counts from the first paint. A request can hold the loop for seconds before
  // it, and a press must not answer a question that was not on the screen yet.
  void painted(uint32_t now){if(state==ASKED){state=SHOWN;started=quietSince=now;}}
  // `current` is the subject as it is now, 0 when nothing is left to approve.
  // `event` comes from the Debouncer: 1 is a short press, 2 a long one.
  Answer poll(uint32_t now,uint32_t current,bool pressed,uint8_t event){
    if(state==IDLE)return NONE;
    // Rest counts from the first poll that sees the button released. A held loop is no rest.
    if(pressed||wasPressed||event)quietSince=now;
    wasPressed=pressed;
    const bool quiet=uint32_t(now-quietSince)>=QUIET_MS;
    if(state==CLOSING){if(quiet)state=IDLE;return NONE;}
    if(current!=asked||uint32_t(now-started)>=ANSWER_MS)return close(NO);
    if(state==ASKED)return NONE;
    if(state==SHOWN){if(quiet&&uint32_t(now-started)>=READ_MS)state=READY;return NONE;}
    return event==1?close(YES):event?close(NO):NONE;
  }
 private:
  enum State:uint8_t { IDLE, ASKED, SHOWN, READY, CLOSING };
  State state=IDLE;
  bool wasPressed=false;
  uint32_t started=0,quietSince=0,asked=0;
  Answer close(Answer answer){state=CLOSING;return answer;}
};
// What the answer YES opens for the network address that asked, and for no other.
// 64-bit milliseconds, so that an old answer never becomes valid again.
class ApprovedDownload {
 public:
  void askedBy(uint32_t client){asker=client;until=0;}
  uint32_t client()const{return asker;} // the OLED shows it, so that a press cannot serve a stranger
  bool asked(uint32_t client)const{return client&&client==asker;}
  void approve(uint64_t now){until=now+PressApproval::ANSWER_MS;}
  void end(){asker=0;until=0;}
  bool allows(uint64_t now,uint32_t client)const{return asked(client)&&now<until;}
 private:
  uint32_t asker=0;
  uint64_t until=0;
};
} // namespace fort
