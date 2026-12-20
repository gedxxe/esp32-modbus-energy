// SPDX-License-Identifier: GPL-3.0-only
#pragma once
#include <Arduino.h>
#include <atomic>
#include <esp_wifi.h>

namespace fort {
// wifi_ap_record_t does not expose RSN capabilities. Observe only public
// beacon/probe-response metadata for the requested SSID during the scan.
class WiFiBenchScan {
 public:
  explicit WiFiBenchScan(const char *ssid):ssid_(ssid){}
  esp_err_t start(){
    portENTER_CRITICAL(&lock_);
    count_=0;
    portEXIT_CRITICAL(&lock_);
    matches_=0;
    const wifi_promiscuous_filter_t filter{WIFI_PROMIS_FILTER_MASK_MGMT};
    auto code=esp_wifi_set_promiscuous_filter(&filter);
    if(code==ESP_OK)code=esp_wifi_set_promiscuous_rx_cb(receive);
    if(code==ESP_OK){observer()=this;code=esp_wifi_set_promiscuous(true);}
    return code;
  }
  void stop(){
    const auto code=esp_wifi_set_promiscuous(false);
    observer()=nullptr;
    esp_wifi_set_promiscuous_rx_cb(nullptr);
    if(code!=ESP_OK)Serial.printf("[WiFi bench] observer_stop=%s\n",esp_err_to_name(code));
  }
  void report(const wifi_ap_record_t &ap){
    if(strcmp(reinterpret_cast<const char*>(ap.ssid),ssid_))return;
    ++matches_;
    int flags=-1;
    portENTER_CRITICAL(&lock_);
    for(size_t i=0;i<count_;++i)if(!memcmp(rows_[i].bssid,ap.bssid,6)){flags=rows_[i].flags;break;}
    portEXIT_CRITICAL(&lock_);
    Serial.printf("[WiFi bench] bssid=%02x:%02x:%02x:%02x:%02x:%02x channel=%u rssi=%d auth=%u pairwise=%u pmf_capable=%d pmf_required=%d\n",
                  ap.bssid[0],ap.bssid[1],ap.bssid[2],ap.bssid[3],ap.bssid[4],ap.bssid[5],ap.primary,ap.rssi,
                  unsigned(ap.authmode),unsigned(ap.pairwise_cipher),
                  flags<0?-1:int((flags&PMF_CAPABLE)!=0),flags<0?-1:int((flags&PMF_REQUIRED)!=0));
  }
  unsigned matches()const{return matches_;}

 private:
  static constexpr int PMF_CAPABLE=1<<7,PMF_REQUIRED=1<<6;
  static constexpr size_t MAX_OBSERVATIONS=16;

  static std::atomic<WiFiBenchScan*> &observer(){
    static std::atomic<WiFiBenchScan*> active{nullptr};
    return active;
  }

  static int rsnFlags(const uint8_t *ie,size_t size){
    // Version, group cipher, pairwise suites, AKM suites, optional capabilities.
    if(size<6||ie[0]!=1||ie[1]!=0)return -1;
    size_t offset=6;
    for(unsigned list=0;list<2;++list){
      if(size-offset<2)return -1;
      const size_t suites=ie[offset]|(size_t(ie[offset+1])<<8);
      offset+=2;
      if(!suites||suites>(size-offset)/4)return -1;
      offset+=4*suites;
    }
    if(offset==size)return 0;
    return size-offset>=2?ie[offset]:-1;
  }
  static void receive(void *packet,wifi_promiscuous_pkt_type_t type){
    auto *self=observer().load();
    if(!self||type!=WIFI_PKT_MGMT)return;
    const auto &frame=*static_cast<const wifi_promiscuous_pkt_t*>(packet);
    // 24-byte header, 12-byte fixed fields, then IEs and the 4-byte FCS.
    if(frame.rx_ctrl.sig_len<40||(frame.payload[0]!=0x80&&frame.payload[0]!=0x50))return;
    const size_t end=frame.rx_ctrl.sig_len-4;
    bool match=false,rsnSeen=false;
    int flags=-1;
    for(size_t pos=36;pos+2<=end;){
      const uint8_t id=frame.payload[pos],len=frame.payload[pos+1];
      pos+=2;
      if(len>end-pos)return;
      if(id==0)match=len==strlen(self->ssid_)&&!memcmp(frame.payload+pos,self->ssid_,len);
      if(id==48){rsnSeen=true;flags=rsnFlags(frame.payload+pos,len);}
      pos+=len;
    }
    if(!match)return;
    if(!rsnSeen)flags=0;
    portENTER_CRITICAL(&self->lock_);
    const auto *bssid=frame.payload+16;
    size_t i=0;
    while(i<self->count_&&memcmp(self->rows_[i].bssid,bssid,6))++i;
    if(i<MAX_OBSERVATIONS){
      if(i==self->count_){memcpy(self->rows_[i].bssid,bssid,6);++self->count_;}
      self->rows_[i].flags=flags;
    }
    portEXIT_CRITICAL(&self->lock_);
  }

  struct Observation{uint8_t bssid[6];int16_t flags;};
  const char *ssid_;
  portMUX_TYPE lock_=portMUX_INITIALIZER_UNLOCKED;
  Observation rows_[MAX_OBSERVATIONS]{};
  size_t count_=0;
  unsigned matches_=0;
};
} // namespace fort
