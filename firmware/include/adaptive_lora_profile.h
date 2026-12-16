// SPDX-License-Identifier: GPL-3.0-only
#pragma once
#include "adaptive_lora_store.h"
#include "lora_app_payload.h"
#include "app/secure_link.h"

namespace fort { namespace adaptive {
// Called after structural CSV or NVS validation. Use the upstream decoder for
// all regional checks, then bind the application and verify both duty budgets.
inline const char *validateProfile(const Credential &c){
  using namespace adaptive_lora;
  static_assert(PROFILE_SIZE==kConfigBlobSize && BOUND_SIZE==CLIENT_RECORD_SIZE+kNetworkProfileDigestBytes);
  DeviceConfig cfg{};
  if(const char *error=decodeConfig(c.device,sizeof(c.device),cfg))return error;
  if(cfg.role!=DeviceRole::CLIENT||cfg.workload!=Workload::APPLICATION||
     cfg.payloadCeiling!=lora_app::PAYLOAD_CEILING)return "station_profile_mismatch";
  uint8_t digest[kNetworkProfileDigestBytes];
  if(!networkProfileDigest(cfg,digest)||memcmp(digest,c.record+CLIENT_RECORD_SIZE,sizeof(digest)))
    return "security_profile_mismatch";
  const auto &profile=*regulatory::find(cfg.site.profile);
  return multiclient::scheduleFeasibility(regulatory::accessRules(profile,true),
    regulatory::accessRules(profile,false),c.clients,cfg.payloadCeiling).reason;
}

}} // namespace fort::adaptive
