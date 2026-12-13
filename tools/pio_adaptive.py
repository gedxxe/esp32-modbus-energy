# SPDX-License-Identifier: GPL-3.0-only
"""Project and library flags only. No change to the ESP-IDF configuration."""
import os

Import("env")
scheduler = os.getenv("STATION_SCHEDULER", "FRESHNESS")
if scheduler not in ("ROTATION", "FRESHNESS"):
    raise ValueError("STATION_SCHEDULER must be ROTATION or FRESHNESS")
env.Append(CPPDEFINES=[("RADIOLIB_STATIC_ONLY", 1),
                       ("ADAPTIVE_LORA_SECURE_APP_ONLY", 1),
                       ("ADAPTIVE_LORA_SCHEDULER", int(scheduler == "FRESHNESS"))])
print("Adaptive-LoRa Client build preset=" + scheduler)
