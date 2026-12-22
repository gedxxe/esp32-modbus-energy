// SPDX-License-Identifier: GPL-3.0-only
// The only copy of the UART events and of the raw capture. Core 1 is the only
// writer: it completes an entry first and stores it under the lock. A page
// copies one entry per lock and formats or sends nothing while it holds it.
#pragma once
#include "flow.h"
namespace fort {
constexpr uint8_t FLOW_PAGE_EVENTS=8;
struct FlowRange {uint32_t sequence=0,oldest=0;uint8_t count=0;};
struct FlowPage {bool gap=false,more=false;};
struct TraceInfo {uint32_t generation=0;uint8_t count=0;bool active=false;};
template<class Lock> class UartHistory {
  UartFlow flow;
  TraceCapture trace;
  bool copyEvent(uint32_t seq,FlowEvent &out)const{
    Lock lock;const uint32_t age=flow.sequence-seq;
    if(age>=flow.count)return false;
    out=flow.at(uint8_t(flow.count-1-age));return true;
  }
  bool copyFrame(uint32_t generation,uint8_t index,TraceFrame &out)const{
    Lock lock;if(trace.generation!=generation)return false;
    out=trace.frames[index];return true;
  }
public:
  uint32_t boot=0; // set once, before the tasks start
  explicit UartHistory(uint32_t sequence=0){flow.sequence=sequence;}
  void add(const FlowEvent &event){Lock lock;flow.store(event);}
  void add(const TraceFrame &frame){Lock lock;trace.store(frame);}
  bool beginTrace(){Lock lock;if(trace.active)return false;trace.begin();return true;}
  void stopTrace(){Lock lock;trace.stop();}
  bool tracing()const{return traceInfo().active;}
  FlowRange flowRange()const{
    Lock lock;FlowRange range;range.sequence=flow.sequence;range.count=flow.count;
    range.oldest=flow.count?flow.at(0).seq:0;return range;
  }
  TraceInfo traceInfo()const{
    Lock lock;TraceInfo info;info.generation=trace.generation;info.count=trace.count;info.active=trace.active;return info;
  }
  // One page of the range after the cursor of the client. An event that was
  // replaced since the range was read leaves a gap.
  template<class Emit> FlowPage readFlow(const FlowRange &range,uint32_t after,Emit emit)const{
    FlowPage page;page.gap=range.count&&after&&int32_t(range.oldest-after)>1;
    uint8_t emitted=0;FlowEvent event;
    for(uint8_t i=0;i<range.count;++i){
      const uint32_t seq=range.oldest+i;if(after&&int32_t(seq-after)<=0)continue;
      if(emitted>=FLOW_PAGE_EVENTS){page.more=true;break;}
      if(!copyEvent(seq,event)){if(after||emitted)page.gap=true;continue;}
      ++emitted;emit(event);
    }
    return page;
  }
  // begin() receives the head and drops the rows of an earlier pass. A new pass
  // needs a restarted capture, so a command that the web task had queued before.
  template<class Begin,class Emit> void readTrace(Begin begin,Emit emit)const{
    TraceFrame frame;
    for(;;){
      const TraceInfo info=traceInfo();begin(info);uint8_t i=0;
      while(i<info.count&&copyFrame(info.generation,i,frame)){emit(frame);++i;}
      if(i>=info.count)return;
    }
  }
};
} // namespace fort
