// SPDX-License-Identifier: GPL-3.0-only
#pragma once
#include <esp_wifi.h>

namespace fort {
// Core 0 owns scan results. The Arduino scan callback must not be armed with
// WIFI_SCANNING_BIT, since it allocates and frees its own copy of the list.
inline esp_err_t startWiFiScanRadio(){
  wifi_scan_config_t config{};
  config.home_chan_dwell_time=50;
  config.scan_type=WIFI_SCAN_TYPE_ACTIVE;
  config.scan_time.active.min=100;
  config.scan_time.active.max=200;
  return esp_wifi_scan_start(&config,false);
}

inline void clearWiFiScanRadio(){
  esp_wifi_scan_stop();
  esp_wifi_clear_ap_list();
}

template<class Collect,class Allow>
esp_err_t readWiFiScanRecords(Collect collect,Allow allow){
  uint16_t count=0;
  esp_err_t code=esp_wifi_scan_get_ap_num(&count);
  wifi_ap_record_t record{};
  for(uint16_t i=0;i<count&&code==ESP_OK;++i){
    if(!allow()){code=ESP_ERR_TIMEOUT;break;}
    code=esp_wifi_scan_get_ap_record(&record);
    if(code==ESP_OK)collect(record);
  }
  const esp_err_t cleared=esp_wifi_clear_ap_list();
  return code==ESP_OK?cleared:code;
}
} // namespace fort
