/* stub: see README.md */
#ifndef STUB_TASK_H
#define STUB_TASK_H
#include "FreeRTOS.h"
typedef void *TaskHandle_t;
#define taskSCHEDULER_RUNNING 2
typedef void (*TaskFunction_t)(void *);
BaseType_t xTaskCreate(TaskFunction_t fn, const char *name, uint16_t stack, void *arg, UBaseType_t prio, TaskHandle_t *h);
void vTaskStartScheduler(void);
void vTaskDelete(TaskHandle_t t);
void vTaskDelay(TickType_t t);
void vTaskDelayUntil(TickType_t *last, TickType_t inc);
TickType_t xTaskGetTickCount(void);
BaseType_t xTaskGetSchedulerState(void);
const char *pcTaskGetName(TaskHandle_t t);
UBaseType_t uxTaskGetStackHighWaterMark(TaskHandle_t t);
unsigned long ulTaskGetIdleRunTimePercent(void);
#endif
