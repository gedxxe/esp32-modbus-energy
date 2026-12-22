// SPDX-License-Identifier: GPL-3.0-only
// UART history shared by both cores: core 1 adds, the page copies one entry at a time.
#include "uart_history.h"
#include <assert.h>
#include <functional>
#include <stdio.h>
#include <vector>
using namespace fort;
// Fails when a lock is taken while another one is held.
struct TestLock {
  static int held,taken;
  TestLock(){assert(!held);++held;++taken;}
  ~TestLock(){--held;}
};
int TestLock::held=0,TestLock::taken=0;
using History=UartHistory<TestLock>;
struct Page {
  uint32_t sequence,oldest;bool gap,more;
  std::vector<FlowEvent> rows;
};
// Every field follows from the number, so a mixed entry is visible.
FlowEvent numbered(uint32_t n){
  uint8_t bytes[FLOW_FRAME_BYTES];
  for(uint8_t &b:bytes)b=uint8_t(n);
  return FlowEvent::make(uint8_t(1+n%6),n,9600+n,'E',uint8_t(n),uint16_t(n),uint8_t(n),bytes,sizeof(bytes),n%2,n%3==0,TRACE_OK,1,2,3,uint8_t(n%5),uint8_t(1+n%2));
}
void whole(const FlowEvent &e){
  const FlowEvent expected=numbered(e.atUs);
  assert(e.baud==expected.baud&&e.kind==expected.kind&&e.parity==expected.parity&&e.slave==expected.slave&&
         e.address==expected.address&&e.words==expected.words&&e.size==expected.size&&e.overflow==expected.overflow&&
         e.diagnostic==expected.diagnostic&&e.result==expected.result&&e.rxPin==expected.rxPin&&e.txPin==expected.txPin&&
         e.dirPin==expected.dirPin&&e.profile==expected.profile&&e.stopBits==expected.stopBits&&
         !memcmp(e.bytes,expected.bytes,sizeof(e.bytes)));
}
Page read(const History &history,uint32_t after,const std::function<void()> &between=[]{}){
  const FlowRange range=history.flowRange();
  Page page{range.sequence,range.oldest,false,false,{}};
  const FlowPage end=history.readFlow(range,after,[&](const FlowEvent &e){assert(!TestLock::held);whole(e);page.rows.push_back(e);between();});
  page.gap=end.gap;page.more=end.more;return page;
}
// The rule of the page when it still read one consistent copy of the ring.
Page reference(const UartFlow &flow,uint32_t after){
  Page page{flow.sequence,flow.count?flow.at(0).seq:0,flow.count&&after&&int32_t(flow.at(0).seq-after)>1,false,{}};
  uint8_t emitted=0;
  for(uint8_t i=0;i<flow.count;++i){const FlowEvent &e=flow.at(i);if(after&&int32_t(e.seq-after)<=0)continue;
    if(emitted++>=8){page.more=true;break;}
    page.rows.push_back(e);
  }
  return page;
}
void same(const Page &a,const Page &b){
  assert(a.sequence==b.sequence&&a.oldest==b.oldest&&a.gap==b.gap&&a.more==b.more&&a.rows.size()==b.rows.size());
  for(size_t i=0;i<a.rows.size();++i)assert(a.rows[i].seq==b.rows[i].seq&&a.rows[i].atUs==b.rows[i].atUs);
}
void add(History &history,uint32_t &n){history.add(numbered(++n));}
void quietPagesAreUnchanged(){
  // Also across both wraps of the 32-bit sequence.
  for(uint32_t start:{0U,0xffffffe8U,0x7ffffff0U}){
    UartFlow flow;flow.sequence=start;History history(start);
    for(uint32_t total=0;total<=80;++total){
      for(uint32_t back=0;back<=total+3;++back)
        same(read(history,flow.sequence-back),reference(flow,flow.sequence-back));
      for(uint32_t after:{0U,1U,flow.sequence+1,flow.sequence+50,0x80000000U,0xffffffffU})
        same(read(history,after),reference(flow,after));
      flow.store(numbered(total+1));history.add(numbered(total+1));
    }
  }
}
void eventsBetweenTwoReads(){
  // A reader follows its cursor while core 1 adds 0 to 40 events after each row.
  for(uint32_t burst=0;burst<=40;++burst){
    History history;uint32_t n=0,cursor=0;
    for(int i=0;i<20;++i)add(history,n);
    for(int poll=0;poll<60;++poll){
      bool hole=false;
      const Page page=read(history,cursor,[&]{for(uint32_t i=0;i<burst;++i)add(history,n);});
      for(const FlowEvent &e:page.rows){
        assert(int32_t(e.seq-cursor)>0);          // none twice, order kept
        assert(int32_t(e.seq-page.sequence)<=0);  // never past the sequence of the page
        assert(e.seq==e.atUs);
        if(cursor&&e.seq!=cursor+1)hole=true;
        cursor=e.seq;
      }
      if(hole)assert(page.gap);
      if(page.gap&&!hole)assert(cursor!=page.sequence); // the missing ones follow the last row
      if(!burst){assert(!page.gap);if(!page.more)assert(cursor==n);}
    }
  }
}
void overwrittenWhileReading(){
  History history;uint32_t n=0;
  for(int i=0;i<32;++i)add(history,n);
  bool once=false;
  // Number 1 is copied, then ten events replace 1 to 10: 2 to 10 are lost.
  const Page page=read(history,0,[&]{if(!once)for(int i=0;i<10;++i)add(history,n);once=true;});
  assert(page.gap&&page.rows[0].seq==1&&page.rows[1].seq==11&&page.rows.size()==8&&page.more&&page.sequence==32);
  // Everything after the first row is replaced.
  once=false;
  const Page gone=read(history,n-8,[&]{if(!once)for(int i=0;i<40;++i)add(history,n);once=true;});
  assert(gone.gap&&gone.rows.size()==1&&!gone.more);
  // Replaced before the first row: a loss only for a client that has a cursor.
  for(uint32_t back:{0U,32U}){
    const FlowRange range=history.flowRange();const uint32_t after=back?range.sequence-back:0;
    for(int i=0;i<5;++i)add(history,n);
    uint32_t first=0;
    const FlowPage late=history.readFlow(range,after,[&](const FlowEvent &e){if(!first)first=e.seq;});
    assert(late.gap==(back!=0)&&first==range.oldest+5);
  }
}
void oneEntryPerLock(){
  History history;uint32_t n=0;
  for(int i=0;i<8;++i)add(history,n);
  TestLock::taken=0;add(history,n);assert(TestLock::taken==1);
  TestLock::taken=0;const Page page=read(history,1);
  assert(page.rows.size()==8&&TestLock::taken==9); // the range and eight events
}
TraceFrame traced(uint32_t generation,uint8_t index){
  uint8_t tx[8],rx[9];memset(tx,int(generation),sizeof(tx));memset(rx,index,sizeof(rx));
  return TraceFrame::make(tx,rx,sizeof(rx),false,generation*100+index,9600,'N',index,index,2,1,false);
}
void traceRestart(){
  // Core 1 restarts the capture after any row and fills 0 to 12 new frames.
  for(int at=0;at<12;++at)for(int filled=0;filled<=12;++filled){
    History history;uint32_t generation=0;int index=0;
    const auto start=[&]{history.beginTrace();++generation;index=0;};
    const auto fill=[&](int count){while(count--)history.add(traced(generation,uint8_t(index++)));};
    assert(!history.tracing());history.add(traced(9,9));assert(!history.traceInfo().count);
    start();assert(history.tracing());fill(12);assert(!history.tracing());
    int rows=0;TraceInfo info;std::vector<TraceFrame> frames;
    history.readTrace([&](const TraceInfo &now){info=now;frames.clear();},[&](const TraceFrame &frame){
      assert(!TestLock::held);frames.push_back(frame);
      if(rows++==at){start();fill(filled);}
    });
    assert(frames.size()==info.count);
    for(size_t i=0;i<frames.size();++i)
      assert(frames[i].atMs==info.generation*100+i&&frames[i].tx[0]==info.generation&&frames[i].rx[0]==i);
    // After the last row the first capture is already complete.
    assert(info.generation==(at==11?1u:2u)&&info.count==(at==11?12:filled));
  }
  History history;history.beginTrace();history.add(traced(1,0));history.stopTrace();history.add(traced(1,1));
  const TraceInfo info=history.traceInfo();
  assert(info.count==1&&!info.active&&info.generation==1);
}
int main(){
  quietPagesAreUnchanged();eventsBetweenTwoReads();overwrittenWhileReading();oneEntryPerLock();traceRestart();
  puts("UART history tests passed");
}
