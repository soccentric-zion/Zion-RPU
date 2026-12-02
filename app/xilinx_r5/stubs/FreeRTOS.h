/* stub: see README.md */
#ifndef STUB_FREERTOS_H
#define STUB_FREERTOS_H
#include <stddef.h>
#include <stdint.h>
typedef uint32_t TickType_t;
typedef long BaseType_t;
typedef unsigned long UBaseType_t;
#define portMAX_DELAY 0xFFFFFFFFu
#define pdTRUE 1
#define pdFALSE 0
#define pdPASS 1
#define configTICK_RATE_HZ 1000u
#define portTICK_PERIOD_MS (1000u / configTICK_RATE_HZ)
#define pdMS_TO_TICKS(ms) ((TickType_t)(((uint64_t)(ms) * configTICK_RATE_HZ) / 1000u))
#define configGENERATE_RUN_TIME_STATS 0
#define INCLUDE_xTaskGetIdleTaskHandle 0
void taskENTER_CRITICAL(void);
void taskEXIT_CRITICAL(void);
size_t xPortGetFreeHeapSize(void);
#endif
