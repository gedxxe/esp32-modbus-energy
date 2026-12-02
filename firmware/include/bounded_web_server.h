// SPDX-License-Identifier: GPL-3.0-only
#pragma once
#include <WebServer.h>
#include <cstdint>
#include "web_request_frame.h"

namespace fort {
// Stop feeding lwIP while the largest free block is below this floor. Wi-Fi TX
// buffers come from the same heap; pushing a 158 KB bundle to two phones drove
// the minimum free heap to 224 bytes on the field station.
constexpr size_t SEND_HEAP_FLOOR=8192;
// Keeps the existing synchronous WebServer transport behavior isolated from
// the application. An idle-pump callback is injected by the UI task: this
// module does not own RTOS, LoRa, Modbus or credentials.
class BoundedWebServer final : public WebServer {
 public:
  BoundedWebServer(uint16_t port,void (*idlePump)());
  void handleClient() override;
  uint8_t lastApiId() const {return lastApiId_;}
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
