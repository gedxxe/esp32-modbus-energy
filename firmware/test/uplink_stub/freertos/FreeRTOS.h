// SPDX-License-Identifier: GPL-3.0-only
#pragma once
#include <cstdint>
typedef int BaseType_t;
typedef void *QueueHandle_t, *SemaphoreHandle_t, *TaskHandle_t;
constexpr BaseType_t pdTRUE = 1, pdPASS = 1;
constexpr uint32_t pdMS_TO_TICKS(uint32_t ms) { return ms; }
inline QueueHandle_t xQueueCreate(unsigned, unsigned) { return nullptr; }
void testPublish(const void *item, unsigned size); // the test keeps the last copy
template<class T> BaseType_t xQueueOverwrite(QueueHandle_t, const T *item) { testPublish(item, sizeof(T)); return pdTRUE; }
template<class T> BaseType_t xQueuePeek(QueueHandle_t, T *, uint32_t) { return 0; }
BaseType_t testReceive(void *item, unsigned size, uint32_t wait); // the input of the worker comes from the test
template<class T> BaseType_t xQueueReceive(QueueHandle_t, T *item, uint32_t wait) { return testReceive(item, sizeof(T), wait); }
inline TaskHandle_t xTaskGetCurrentTaskHandle() { return nullptr; }
inline BaseType_t xTaskCreatePinnedToCore(void (*)(void *), const char *, uint32_t, void *, unsigned, TaskHandle_t *, int) { return 0; }
