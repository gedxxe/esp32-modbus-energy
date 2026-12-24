// Random and damaged input for the two parsers that read bytes from outside at
// any time: Modbus answers and HTTP requests. The sequence is fixed.
#include "FortTransport.h"
// One translation unit: the clock of the stub is separate for each source file.
#include "../lib/FortMeter/src/ModbusMaster.cpp"
#include "web_request_frame.h"
#include <assert.h>
#include <iostream>
#undef assert
#define assert(x) do { if(!(x)) { std::cerr << "FAIL line " << __LINE__ << ": " << #x << "\n"; std::exit(1); } } while(0)
using namespace fort;
typedef std::vector<uint8_t> Bytes;
static uint64_t seed=0x9E3779B97F4A7C15ull;
static uint32_t rnd(uint32_t n){seed^=seed<<13;seed^=seed>>7;seed^=seed<<17;return uint32_t(seed>>20)%n;}
static void addCRC(Bytes &frame){const uint16_t c=meterCRC(frame.data(),frame.size());frame.push_back(uint8_t(c));frame.push_back(uint8_t(c>>8));}
static Bytes answer(uint8_t id,uint8_t words){Bytes f{id,3,uint8_t(2*words)};for(int i=0;i<2*words;++i)f.push_back(uint8_t(rnd(256)));addCRC(f);return f;}

static void modbus(bool raw){
  HardwareSerial port(1);FortTransport transport(port);
  transport.options.rawFC03=raw;transport.options.responseMs=30;transport.options.gapMs=5;
  unsigned accepted=0;
  for(int n=0;n<20000;++n){
    MeterLink link;link.id=uint8_t(1+rnd(247));
    const uint8_t words=uint8_t(1+rnd(MAX_FC03_WORDS));const uint16_t address=uint16_t(rnd(65000));
    Bytes request{link.id,3,uint8_t(address>>8),uint8_t(address),0,words};addCRC(request);
    const Bytes good=answer(link.id,words);Bytes reply=good;
    const unsigned kind=rnd(10);
    switch(kind){
      case 1:reply[rnd(reply.size())]^=uint8_t(1u<<rnd(8));break;
      case 2:reply.resize(rnd(reply.size()));break;
      case 3:reply=request;if(rnd(2))reply.insert(reply.end(),good.begin(),good.end());break;
      case 4:reply.insert(reply.begin(),1+rnd(20),uint8_t(rnd(256)));break;
      case 5:reply=answer(uint8_t(1+rnd(247)),words);break;
      case 6:reply=answer(link.id,uint8_t(1+rnd(24)));break;
      case 7:reply={link.id,0x83,uint8_t(rnd(256))};addCRC(reply);break;
      case 8:reply.clear();for(unsigned i=rnd(300);i--;)reply.push_back(rnd(3)?uint8_t(rnd(256)):link.id);break;
      case 9:reply.insert(reply.end(),1+rnd(20),uint8_t(rnd(256)));break;
    }
    if(!rnd(8))for(unsigned i=rnd(200);i--;)port.incoming.push_back(uint8_t(rnd(256))); // late bytes of an earlier request
    port.replies.clear();port.replies.push_back(reply);
    uint16_t out[MAX_FC03_WORDS+1];for(auto &word:out)word=0xA55A;
    const uint32_t began=millis();
    const uint8_t status=transport.read(link,address,words,out);
    assert(uint32_t(millis()-began)<=40&&transport.last.rxSize<=sizeof(transport.last.rx));
    if(!kind)assert(!status);
    const uint8_t used=status?0:words;
    if(!status){
      ++accepted;
      const uint8_t *frame=transport.last.rx+transport.last.frameOffset;const size_t size=5+2*words;
      assert(frame[0]==link.id&&frame[1]==3&&frame[2]==2*words);
      assert(meterCRC(frame,size-2)==(frame[size-2]|frame[size-1]<<8));
      if(!raw)assert(transport.last.rxSize==size);
      for(unsigned i=0;i<words;++i)assert(out[i]==(frame[3+2*i]<<8|frame[4+2*i]));
    }
    for(unsigned i=used;i<=MAX_FC03_WORDS;++i)assert(out[i]==0xA55A); // a refused answer writes nothing
    port.incoming.clear();port.transmitted.clear();pinEvents.clear();
  }
  assert(accepted>2000&&accepted<14000);
}

// The result must not depend on how the request is cut into pieces.
static int inspect(const std::string &request,bool pieces,size_t &length){
  WebRequestFrame frame;size_t got=0;
  while(got<request.size()){
    const size_t capacity=frame.length?frame.length:2048;
    size_t step=pieces?1+rnd(60):2048;
    step=std::min(step,std::min(capacity,request.size())-got);
    got+=step;
    const std::vector<char> exact(request.begin(),request.begin()+got);
    if(!frame.inspect(exact.data(),got))return 0;
    if(frame.complete(got)){length=frame.length;return 2;}
    assert(got<(frame.length?frame.length:2048));
  }
  return 1;
}
static void requests(){
  static const char *const headers[]={"Host: 192.0.2.1","Content-Length: 5","content-LENGTH:\t5 ","Content-Length: 99999999999999999999",
    "Content-Length:","Content-Length: -1","Transfer-Encoding: chunked","Content-Type: Multipart/form-data; boundary=x","X-Token: a","Bad line","Name : x",": x"};
  unsigned results[3]={};
  for(int n=0;n<20000;++n){
    std::string request=rnd(2)?"POST /api/x?a=1&b=2 HTTP/1.1\r\n":"GET / HTTP/1.1\r\n";
    bool refuse=false;unsigned lengths=0;
    for(unsigned k=rnd(4);k--;){const unsigned h=rnd(3)?rnd(3):rnd(12);if(h==1||h==2)++lengths;else if(h>2&&h!=8)refuse=true;request+=headers[h];request+="\r\n";}
    if(lengths>1)refuse=true;
    request+="\r\n";if(lengths)request+="a=1&b";
    const bool damaged=!rnd(3);
    if(damaged){const size_t at=rnd(request.size());if(rnd(2))request[at]="\r\n: &a"[rnd(6)];else request.resize(at);}
    size_t whole=0,cut=0;
    const int first=inspect(request,false,whole),second=inspect(request,true,cut);
    assert(first==second&&whole==cut);
    if(!damaged)assert(first==(refuse?0:2)&&(refuse||whole==request.size()));
    ++results[first];
  }
  assert(results[0]>2000&&results[1]>20&&results[2]>2000);
}
int main(){
  modbus(false);modbus(true);requests();
  std::cout<<"PASS: 40000 random Modbus answers on both reading paths, 20000 HTTP requests in random pieces\n";
}
