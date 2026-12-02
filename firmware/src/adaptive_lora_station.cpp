// SPDX-License-Identifier: GPL-3.0-only
#include "adaptive_lora_station.h"
#include "app/multiclient_link.h"
#include "app/secure_link.h"
#include "app/nvs_config_store.h"
#include "common/radio/radio_driver.h"
#include "common/radio/sx1262_hardware.h"
#include "research_roster.h"

static_assert(adaptive_lora::multiclient::kWireVersion==7,"Adaptive-LoRa wire version must be 7");
static_assert(adaptive_lora::multiclient::kScheduleVersion==2,"Adaptive-LoRa schedule version must be 2");
static_assert(adaptive_lora::multiclient::kBenchPayloadBytes==32,"Adaptive-LoRa bench payload must be 32 bytes");

namespace fort { namespace adaptive {
const char *upstreamCommit(){return "e6181be081638f9ebb29b0a94bff488161cdcfbf";}
} }
