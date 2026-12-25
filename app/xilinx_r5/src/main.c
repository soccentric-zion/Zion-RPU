/**
 * @file main.c
 * @brief zion-rpu firmware entry: board bring-up, tasks, FreeRTOS scheduler.
 * @author sandesh ghimire
 * @copyright (C) SOCCENTRIC LLC
 *
 * Tasks
 *   io    (prio 6)  fixed-period pin sampling, debounce, output driving. Never blocks on I/O.
 *   link  (prio 4)  OpenAMP service, zion-link engine: handshake, heartbeat, control, reporting.
 *   (console output is serialised by a mutex; there is no separate console task.)
 *
 * Boot sequence is logged on the PS UART so a bring-up failure is visible without a debugger.
 */
#include <stdio.h>
#include <string.h>

#include "FreeRTOS.h"
#include "semphr.h"
#include "task.h"
#include "xil_printf.h"
#include "zion_rpu_app.h"
#include "zion_rpu_board.h"

#ifndef ZION_RPU_BUILD_ID
#define ZION_RPU_BUILD_ID "unknown"
#endif
#ifndef ZION_RPU_VERSION_MAJOR
#define ZION_RPU_VERSION_MAJOR 0
#define ZION_RPU_VERSION_MINOR 1
#define ZION_RPU_VERSION_PATCH 0
#endif

extern void zr_rpmsg_forget_peer(void);

/* ---- time: PMU cycle counter extended to 64 bits ------------------------------------------- */

static uint32_t s_last_cc;
static uint64_t s_cc_hi;

static void time_init(void)
{
    uint32_t v;
    __asm volatile("mrc p15, 0, %0, c9, c12, 0" : "=r"(v));
    v |= 1u | 4u | 2u; /* enable, reset cycle counter, reset event counters */
    __asm volatile("mcr p15, 0, %0, c9, c12, 0" ::"r"(v));
    __asm volatile("mrc p15, 0, %0, c9, c12, 1" : "=r"(v));
    v |= 0x80000000u; /* enable the cycle counter */
    __asm volatile("mcr p15, 0, %0, c9, c12, 1" ::"r"(v));
}

/** Microseconds since boot. Must be called at least once per ~8 s (the 32-bit counter wraps). */
static uint64_t now_us(void *ctx)
{
    uint32_t cc;
    uint64_t t;
    (void)ctx;
    taskENTER_CRITICAL();
    __asm volatile("mrc p15, 0, %0, c9, c13, 0" : "=r"(cc));
    if (cc < s_last_cc) {
        s_cc_hi += (1ull << 32);
    }
    s_last_cc = cc;
    t = s_cc_hi + cc;
    taskEXIT_CRITICAL();
    return (t * 1000000ull) / ZION_RPU_CPU_HZ;
}

uint64_t zr_now_us(void)
{
    return now_us(NULL);
}

/* ---- ports ---------------------------------------------------------------------------------- */

static zl_engine_t s_engine;
static TaskHandle_t s_io_task, s_link_task;
static SemaphoreHandle_t s_engine_lock;

static int p_send(void *c, const uint8_t *b, size_t n)
{
    (void)c;
    return zr_rpmsg_send(b, n);
}
static int p_recv(void *c, uint8_t *b, size_t cap)
{
    (void)c;
    return zr_rpmsg_recv(b, cap);
}
static uint32_t p_gpio_read(void *c)
{
    (void)c;
    return zr_gpio_read();
}
static void p_gpio_write(void *c, uint32_t m, uint32_t v)
{
    (void)c;
    zr_gpio_write(m, v);
}
static void p_log(void *c, zl_severity_t s, const char *m)
{
    (void)c;
    zr_log(s, m);
}
static uint32_t p_heap(void *c)
{
    (void)c;
    return (uint32_t)xPortGetFreeHeapSize();
}
static void p_lock(void *c)
{
    (void)c;
    (void)xSemaphoreTake(s_engine_lock, portMAX_DELAY);
}
static void p_unlock(void *c)
{
    (void)c;
    (void)xSemaphoreGive(s_engine_lock);
}

static uint8_t p_load(void *c)
{
    (void)c;
#if (configGENERATE_RUN_TIME_STATS == 1) && (INCLUDE_xTaskGetIdleTaskHandle == 1)
    return (uint8_t)(100u - ulTaskGetIdleRunTimePercent());
#else
    return 0u; /* needs run-time stats enabled in the BSP */
#endif
}

static uint8_t p_tasks(void *c, zl_task_info_t *out, uint8_t max)
{
    uint8_t n = 0;
    (void)c;
    if (n < max && s_io_task != NULL) {
        (void)snprintf(out[n].name, sizeof(out[n].name), "io");
        out[n].stack_hwm_words = (uint32_t)uxTaskGetStackHighWaterMark(s_io_task);
        out[n].runtime_pct = 0u;
        n++;
    }
    if (n < max && s_link_task != NULL) {
        (void)snprintf(out[n].name, sizeof(out[n].name), "link");
        out[n].stack_hwm_words = (uint32_t)uxTaskGetStackHighWaterMark(s_link_task);
        out[n].runtime_pct = 0u;
        n++;
    }
    return n;
}

/* ---- tasks ---------------------------------------------------------------------------------- */

static uint32_t engine_io_period_us(void)
{
    uint32_t us;
    p_lock(NULL);
    us = s_engine.io.period_us;
    p_unlock(NULL);
    return us;
}

static void io_task(void *arg)
{
    TickType_t last = xTaskGetTickCount();
    uint32_t last_us = 0u;
    (void)arg;
    for (;;) {
        /* Read the period under the engine lock: SetConfig updates it from the
         * link task. Round to the nearest 1 ms tick instead of truncating, and
         * restart the delay schedule when SetConfig changes the period. */
        const uint32_t us = engine_io_period_us();
        if (us != last_us) {
            last_us = us;
            last = xTaskGetTickCount();
        }
        uint32_t ms = (us + 500u) / 1000u;
        if (ms == 0u) {
            ms = 1u;
        }
        TickType_t period = pdMS_TO_TICKS(ms);
        if (period == 0u) {
            period = 1u;
        }
        zl_engine_io_tick(&s_engine);
        vTaskDelayUntil(&last, period);
    }
}

static void link_task(void *arg)
{
    int started = 0;
    zl_link_state_t prev = ZL_LINK_DOWN;
    int rc;
    (void)arg;

    rc = zr_rpmsg_init();
    if (rc != 0) {
        char m[48];
        (void)snprintf(m, sizeof(m), "rpmsg init failed (%d); I/O task keeps running", rc);
        zr_log(ZL_SEV_ERROR, m);
        zl_engine_note_fault(&s_engine);
        vTaskDelete(NULL);
        return;
    }
    zr_log(ZL_SEV_INFO, "rpmsg up, waiting for the APU (zion-apud) to bind endpoint " ZION_RPU_EPT_NAME);
    zr_ipc_init();

    for (;;) {
        uint32_t wait = zl_engine_next_wake_ms(&s_engine);
        if (wait > ZION_RPU_LINK_POLL_MAX_MS) {
            wait = ZION_RPU_LINK_POLL_MAX_MS;
        }
        zr_rpmsg_service(wait < 2u ? 2u : wait);
        zr_ipc_poll();

        if (!started && zr_rpmsg_is_ready()) {
            zl_engine_link_up(&s_engine);
            started = 1;
        }
        if (started) {
            zl_engine_poll(&s_engine);
            if (zl_engine_link_state(&s_engine) == ZL_LINK_LOST && prev != ZL_LINK_LOST) {
                zr_rpmsg_forget_peer(); /* a restarted APU comes back with a different address */
            }
            prev = zl_engine_link_state(&s_engine);
        }
        s_engine.stats.faults = zr_fault_count();
    }
}

int main(void)
{
    zl_engine_cfg_t ec;
    zl_ports_t ports;
    const zr_fault_record_t *pf;

    zr_fault_init();
    time_init();
    zr_log_init();
    s_engine_lock = xSemaphoreCreateMutex();

    xil_printf("\r\n=== zion-rpu %d.%d.%d (%s) Cortex-R5F, FreeRTOS ===\r\n", ZION_RPU_VERSION_MAJOR,
               ZION_RPU_VERSION_MINOR, ZION_RPU_VERSION_PATCH, ZION_RPU_BUILD_ID);
    pf = zr_fault_previous();
    if (pf != NULL && pf->count != 0u) {
        xil_printf("previous boot recorded %u fault(s); last kind=%u dfsr=%08x dfar=%08x task=%s\r\n",
                   (unsigned)pf->count, (unsigned)pf->kind, (unsigned)pf->dfsr, (unsigned)pf->dfar, pf->task);
    }

    if (zr_gpio_init() != 0) {
        zr_log(ZL_SEV_ERROR, "GPIO init failed; I/O reads as 0");
    }

    memset(&ports, 0, sizeof(ports));
    ports.now_us = now_us;
    ports.send = p_send;
    ports.recv = p_recv;
    ports.gpio_read = p_gpio_read;
    ports.gpio_write = p_gpio_write;
    ports.log = p_log;
    ports.free_heap = p_heap;
    ports.load_pct = p_load;
    ports.task_info = p_tasks;
    ports.lock = p_lock;
    ports.unlock = p_unlock;

    memset(&ec, 0, sizeof(ec));
    ec.fw_version.major = ZION_RPU_VERSION_MAJOR;
    ec.fw_version.minor = ZION_RPU_VERSION_MINOR;
    ec.fw_version.patch = ZION_RPU_VERSION_PATCH;
    ec.build = ZION_RPU_BUILD_ID;
    ec.boot_id = (uint32_t)now_us(NULL) ^ 0x5A17C0DEu ^ (zr_fault_count() << 24);
    ec.capabilities = ZL_CAP_IO_SAMPLING | ZL_CAP_SET_OUTPUT | ZL_CAP_CONFIG | ZL_CAP_STATUS;
    ec.io.input_mask = zr_gpio_input_mask();
    ec.io.writable_mask = zr_gpio_output_mask();
    ec.io.debounce_samples = ZION_RPU_GPIO_DEBOUNCE_SAMPLES;
    zl_cfg_defaults(&ec.cfg);
    ec.cfg.io_period_us = ZION_RPU_IO_PERIOD_US_DEFAULT;

    if (zl_engine_init(&s_engine, &ec, &ports) != ZL_OK) {
        xil_printf("engine init failed\r\n");
        for (;;) {
        }
    }

    (void)xTaskCreate(io_task, "io", ZION_RPU_TASK_IO_STACK_WORDS, NULL, ZION_RPU_TASK_IO_PRIO, &s_io_task);
    (void)xTaskCreate(link_task, "link", ZION_RPU_TASK_LINK_STACK_WORDS, NULL, ZION_RPU_TASK_LINK_PRIO, &s_link_task);
    vTaskStartScheduler();

    xil_printf("scheduler returned (out of heap?)\r\n");
    for (;;) {
    }
    return 0;
}
