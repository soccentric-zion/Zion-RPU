/**
 * @file log_uart.c
 * @brief Console logging to the PS UART through xil_printf, serialised with a mutex.
 * @author sandesh ghimire
 * @copyright (C) Soccentric LLC
 */
#include "FreeRTOS.h"
#include "semphr.h"
#include "task.h"
#include "xil_printf.h"
#include "zion_rpu_app.h"

static SemaphoreHandle_t s_lock;

void zr_log_init(void)
{
    s_lock = xSemaphoreCreateMutex();
}

void zr_log(zl_severity_t sev, const char *msg)
{
    static const char *const names[] = {"DEBUG", "INFO ", "WARN ", "ERROR", "FATAL"};
    const unsigned idx = ((unsigned)sev <= 4u) ? (unsigned)sev : 4u;
    const int sched = (xTaskGetSchedulerState() == taskSCHEDULER_RUNNING);

    if (sched && s_lock != NULL) {
        (void)xSemaphoreTake(s_lock, portMAX_DELAY);
    }
    xil_printf("[%8u] zion-rpu %s %s\r\n", (unsigned)(xTaskGetTickCount() * portTICK_PERIOD_MS), names[idx], msg);
    if (sched && s_lock != NULL) {
        (void)xSemaphoreGive(s_lock);
    }
}
