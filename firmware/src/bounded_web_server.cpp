// SPDX-License-Identifier: GPL-3.0-only
#include "bounded_web_server.h"
#include "bounded_write.h"
#include "crash_report.h"
#include "heap_gate.h"
#include <Arduino.h>
#include <lwip/sockets.h>
#include <errno.h>
#include <new>
#include <esp_heap_caps.h>

namespace fort {
namespace {
constexpr size_t MIN_PARSE_BLOCK=4096;
// Log requests whose heap low-water mark falls below this value.
constexpr size_t HEAP_REQ_LOG_BELOW=16384;
// Arduino's parser reads from NetworkClient. Supply the already received bytes
// so its per-character Stream timeout never runs on a live socket.
class BufferedRequest final : public NetworkClient {
 public:
  BufferedRequest(const char *bytes,size_t size)
    : nextByte_(bytes),remaining_(size){setTimeout(0);}
  int available() override {return int(remaining_);}
  int read() override {
    if(!remaining_)return -1;
    --remaining_;
    return uint8_t(*nextByte_++);
  }
  int read(uint8_t *bytes,size_t count) override {
    if(count>remaining_)count=remaining_;
    std::memcpy(bytes,nextByte_,count);
    nextByte_+=count;
    remaining_-=count;
    return int(count);
  }
  size_t readBytes(char *bytes,size_t count) override {
    return size_t(read(reinterpret_cast<uint8_t *>(bytes),count));
  }
 private:
  const char *nextByte_;
  size_t remaining_;
};
}

BoundedWebServer::BoundedWebServer(uint16_t port,void (*idlePump)())
  : WebServer(port),idlePump_(idlePump){}

void BoundedWebServer::closeRequest(){
  _currentClient.stop();
  _currentStatus=HC_NONE;
  _currentUpload.reset();
  _currentRaw.reset();
  std::memset(header_,0,sizeof(header_));
  if(request_)std::memset(request_.get(),0,received_);
  request_.reset();
  frame_=WebRequestFrame{};
  received_=0;
}

void BoundedWebServer::handleClient(){
  if(_currentStatus==HC_NONE){
    _currentClient=_server.accept();
    if(!_currentClient)return;
    _currentStatus=HC_WAIT_READ;
    _statusChange=millis();
  }
  const uint32_t age=millis()-_statusChange;
  const int available=_currentClient.available();
  if(age>=5000||(!available&&!_currentClient.connected())||
     (!received_&&!available&&age>250&&_server.hasClient())){
    closeRequest();
    return;
  }
  if(available<=0)return;
  char *bytes=request_?request_.get():header_;
  const size_t capacity=frame_.length?frame_.length:sizeof(header_);
  const size_t room=capacity-received_;
  const size_t chunk=room<1024?room:1024;
  const int count=_currentClient.read(reinterpret_cast<uint8_t *>(bytes)+received_,chunk);
  if(count<=0)return;
  received_+=size_t(count);
  if(!frame_.inspect(bytes,received_)){closeRequest();return;}
  if(!frame_.complete(received_)){
    if(!request_&&frame_.length>sizeof(header_)){
      request_.reset(new(std::nothrow) char[frame_.length]);
      if(!request_){closeRequest();return;}
      std::memcpy(request_.get(),header_,received_);
    }
    return;
  }
  // WebServer allocates request arguments and response headers with operator
  // new, which aborts the firmware when the heap is exhausted. Drop this one
  // request instead; the dashboard retries its polls.
  if(heap_caps_get_largest_free_block(MALLOC_CAP_INTERNAL|MALLOC_CAP_8BIT)<MIN_PARSE_BLOCK){closeRequest();return;}
  BufferedRequest buffered(bytes,frame_.length);
  _clientContentLength=0;
  _hostHeader=String(); // the SDK keeps the value of the previous request
  requestStarted_=millis();
  if(_parseRequest(buffered)&&!buffered.available()){
    _contentLength=CONTENT_LENGTH_NOT_SET;
    _responseCode=0;
    _clearResponseHeaders();
    const uint8_t pathId=crash::apiPathId(_currentUri.c_str());
    if(pathId)lastApiId_=pathId;
    // Field evidence: log any request during which free heap fell below 16 KB,
    // with the request path, so the owner can paste one line instead of a dump.
    const size_t freeBefore=heap_caps_get_free_size(MALLOC_CAP_8BIT);
    char path[40];snprintf(path,sizeof(path),"%s",_currentUri.c_str());
    const bool monitored=heap::beginMinimum();
    _handleRequest();
    if(monitored){
      const heap::Minimum lowest=heap::endMinimum();
      const size_t localMin=lowest.all;
      heap::noteWebMinimum(lowest);
      if(localMin<HEAP_REQ_LOG_BELOW)Serial.printf("[HeapReq] %s before=%u min=%u ms=%lu\n",path,
        unsigned(freeBefore),unsigned(localMin),(unsigned long)(millis()-requestStarted_));
    }
  }
  closeRequest();
}

size_t BoundedWebServer::_currentClientWrite(const char *data,size_t size){
  size_t sent=boundedWrite(data,size,requestStarted_,5000,
    [](){return millis();},
    [this](){return bool(_currentClient.connected());},
    [this](const char *bytes,size_t count){
      int n=::send(_currentClient.fd(),bytes,count,MSG_DONTWAIT);
      return n>=0?n:(errno==EAGAIN||errno==EWOULDBLOCK||errno==EINTR?0:-1);
    },
    [this](){if(idlePump_)idlePump_();});
  if(sent<size)_currentClient.stop();
  return sent;
}

void BoundedWebServer::sendChunk(const char *data,size_t size){
  if(!_chunked){if(size)_currentClientWrite(data,size);return;}
  char head[12];
  const int n=snprintf(head,sizeof(head),"%x\r\n",unsigned(size));
  // A failed write closes the client, so later calls return at once.
  if(_currentClientWrite(head,size_t(n))!=size_t(n))return;
  if(size&&_currentClientWrite(data,size)!=size)return;
  _currentClientWrite("\r\n",2);
  if(!size)_chunked=false;
}

size_t BoundedWebServer::_currentClientWrite_P(PGM_P data,size_t size){
  return _currentClientWrite(data,size);
}
} // namespace fort
