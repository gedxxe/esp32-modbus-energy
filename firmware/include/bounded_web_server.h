// SPDX-License-Identifier: GPL-3.0-only
#pragma once
#include <WebServer.h>
#include <cstdint>
#include "web_request_frame.h"

namespace fort {
// Keeps the existing synchronous WebServer transport behavior isolated from
// the application. An idle-pump callback is injected by the UI task: this
// module does not own RTOS, LoRa, Modbus or credentials.
class BoundedWebServer final : public WebServer {
 public:
  BoundedWebServer(uint16_t port,void (*idlePump)());
  void handleClient() override;
  uint8_t lastApiId() const {return lastApiId_;}
  // WebServer::sendContent writes the chunk terminator with a blocking
  // NetworkClient::write. A reader that stops reading then held loopTask past
  // the 5 s task watchdog (core dump: loopTask in /api/status, select() in
  // NetworkClient::write). Every byte here goes through the bounded writer.
  void sendChunk(const char *data,size_t size);
 protected:
  size_t _currentClientWrite(const char *data,size_t size) override;
  size_t _currentClientWrite_P(PGM_P data,size_t size) override;
 private:
  void closeRequest();
  char header_[WebRequestFrame::HEADER_LIMIT]{};
  std::unique_ptr<char[]> request_;
  WebRequestFrame frame_;
  size_t received_=0;
  uint32_t requestStarted_=0;
  uint8_t lastApiId_=0;
  void (*idlePump_)()=nullptr;
};
} // namespace fort
