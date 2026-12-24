/**
 * @file fault.c
 * @brief Abort/undefined-instruction handlers and FreeRTOS fault hooks with a persistent record.
 * @author sandesh ghimire
 * @copyright (C) SOCCENTRIC LLC
 *
 * The record lives in a .noinit section that the linker script keeps out of .bss, so it survives
 * a remoteproc stop/start. The APU reads it back through Status.faults and the console log, which
 * makes a field failure diagnosable without reflashing debug firmware.
 */
#include <string.h>

#include "FreeRTOS.h"
#include "task.h"
#include "xil_exception.h"
#include "xil_printf.h"
#include "zion_rpu_app.h"
#include "zion_rpu_board.h"

static zr_fault_record_t s_record __attribute__((section(".noinit")));
static zr_fault_record_t s_previous;
static int s_have_previous;

static inline uint32_t rd_dfsr(void)
{
    uint32_t v;
    __asm volatile("mrc p15, 0, %0, c5, c0, 0" : "=r"(v));
    return v;
}
static inline uint32_t rd_dfar(void)
{
    uint32_t v;
    __asm volatile("mrc p15, 0, %0, c6, c0, 0" : "=r"(v));
    return v;
}
static inline uint32_t rd_ifsr(void)
{
    uint32_t v;
    __asm volatile("mrc p15, 0, %0, c5, c0, 1" : "=r"(v));
    return v;
}
static inline uint32_t rd_ifar(void)
{
    uint32_t v;
    __asm volatile("mrc p15, 0, %0, c6, c0, 2" : "=r"(v));
    return v;
}
static inline uint32_t rd_spsr(void)
{
    uint32_t v;
    __asm volatile("mrs %0, spsr" : "=r"(v));
    return v;
}

static void record(uint32_t kind, uint32_t lr)
{
    const char *tn = "";
    if (xTaskGetSchedulerState() == taskSCHEDULER_RUNNING) {
        tn = pcTaskGetName(NULL);
    }
    if (s_record.magic != ZION_RPU_FAULT_MAGIC) {
        memset(&s_record, 0, sizeof(s_record));
        s_record.magic = ZION_RPU_FAULT_MAGIC;
    }
    s_record.kind = kind;
    s_record.dfsr = rd_dfsr();
    s_record.dfar = rd_dfar();
    s_record.ifsr = rd_ifsr();
    s_record.ifar = rd_ifar();
    s_record.lr = lr;
    s_record.spsr = rd_spsr();
    s_record.count++;
    strncpy(s_record.task, tn, sizeof(s_record.task) - 1u);
    xil_printf("\r\nFAULT kind=%u dfsr=%08x dfar=%08x ifsr=%08x ifar=%08x lr=%08x task=%s\r\n", (unsigned)kind,
               (unsigned)s_record.dfsr, (unsigned)s_record.dfar, (unsigned)s_record.ifsr, (unsigned)s_record.ifar,
               (unsigned)lr, s_record.task);
}

static void abort_handler(void *data)
{
    record((uint32_t)(uintptr_t)data, 0u);
    /* A wrong access in the real-time core is not recoverable here: stop and let the APU's
     * heartbeat deadline trigger the previous-image failover. */
    for (;;) {
        __asm volatile("wfi");
    }
}

void zr_fault_init(void)
{
    if (s_record.magic == ZION_RPU_FAULT_MAGIC) {
        memcpy(&s_previous, &s_record, sizeof(s_previous));
        s_have_previous = 1;
    } else {
        memset(&s_record, 0, sizeof(s_record));
        s_record.magic = ZION_RPU_FAULT_MAGIC;
    }
    Xil_ExceptionInit();
    Xil_ExceptionRegisterHandler(XIL_EXCEPTION_ID_DATA_ABORT_INT, abort_handler, (void *)1);
    Xil_ExceptionRegisterHandler(XIL_EXCEPTION_ID_PREFETCH_ABORT_INT, abort_handler, (void *)2);
    Xil_ExceptionRegisterHandler(XIL_EXCEPTION_ID_UNDEFINED_INT, abort_handler, (void *)3);
    Xil_ExceptionEnable();
}

const zr_fault_record_t *zr_fault_previous(void)
{
    return s_have_previous ? &s_previous : NULL;
}

uint32_t zr_fault_count(void)
{
    return s_record.count;
}

/* ---- FreeRTOS hooks (enabled in the BSP: configCHECK_FOR_STACK_OVERFLOW=2, configUSE_MALLOC_FAILED_HOOK=1) */

void vApplicationStackOverflowHook(TaskHandle_t task, char *name)
{
    (void)task;
    record(4u, 0u);
    xil_printf("stack overflow in task %s\r\n", name);
    for (;;) {
        __asm volatile("wfi");
    }
}

void vApplicationMallocFailedHook(void)
{
    record(5u, 0u);
    for (;;) {
        __asm volatile("wfi");
    }
}
