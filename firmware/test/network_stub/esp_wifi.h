#pragma once
#include <stdint.h>
constexpr int ESP_OK=0,ESP_FAIL=-1,WIFI_IF_STA=0,WIFI_AUTH_OPEN=0,WIFI_AUTH_WPA_PSK=1,WIFI_AUTH_WPA2_ENTERPRISE=5;
using esp_err_t=int;
constexpr int ESP_ERR_TIMEOUT=1235,WIFI_SCAN_TYPE_ACTIVE=0;
struct wifi_scan_config_t {
  uint16_t home_chan_dwell_time;
  int scan_type;
  struct {struct {uint32_t min,max;} active;} scan_time;
};
struct wifi_ap_record_t {int8_t rssi;};
struct wifi_config_t {struct {
  uint8_t ssid[32],password[64],channel=0;
  bool bssid_set=false;
  struct {int authmode=0;int rssi=0;} threshold;
  struct {bool capable=false;} pmf_cfg;
} sta;};
int esp_wifi_get_config(int,wifi_config_t*);
int esp_wifi_set_config(int,const wifi_config_t*);
int esp_wifi_sta_enterprise_enable();
int esp_wifi_sta_enterprise_disable();
int esp_wifi_connect();
esp_err_t esp_wifi_scan_start(const wifi_scan_config_t*,bool);
esp_err_t esp_wifi_scan_stop();
esp_err_t esp_wifi_scan_get_ap_num(uint16_t*);
esp_err_t esp_wifi_scan_get_ap_record(wifi_ap_record_t*);
esp_err_t esp_wifi_clear_ap_list();
