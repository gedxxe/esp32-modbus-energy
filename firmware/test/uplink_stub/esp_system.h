// SPDX-License-Identifier: GPL-3.0-only
#pragma once
#include <cstdint>
inline uint32_t esp_get_free_heap_size() { return 100000; }
inline uint32_t esp_random() { return 700; } // a fixed jitter that a test can see
