/**
 * @file main.c
 * @brief zion-rpu-sim: the RPU protocol engine on a Linux host over a Unix datagram socket.
 * @author sandesh ghimire
 * @copyright (C) SOCCENTRIC LLC
 *
 * Runs exactly the same zl_engine code as the Cortex-R5F firmware; only the ports
 * differ (socket instead of RPMsg, simulated pins instead of GPIO). Pair it with
 * zion-apud's "sim" transport for end-to-end tests without hardware.
 *
 *   zion-rpu-sim --bind /tmp/zion/rpu.sock --peer /tmp/zion/apu.sock [--toggle-ms 500]
 */
#define _POSIX_C_SOURCE 200809L
#include <errno.h>
#include <getopt.h>
#include <poll.h>
#include <signal.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/socket.h>
#include <sys/un.h>
#include <time.h>
#include <unistd.h>

#include "zion/rpu/zl_engine.h"

#ifndef ZION_RPU_BUILD_ID
#define ZION_RPU_BUILD_ID "host"
#endif
#ifndef ZION_RPU_VERSION_MAJOR
#define ZION_RPU_VERSION_MAJOR 0
#define ZION_RPU_VERSION_MINOR 1
#define ZION_RPU_VERSION_PATCH 0
#endif

typedef struct {
    int fd;
    struct sockaddr_un peer;
    uint32_t pins;    /* simulated input levels */
    uint32_t outputs; /* last driven outputs */
    uint64_t t0_us;
    bool quiet;
} sim_t;

static volatile sig_atomic_t g_stop;
static volatile sig_atomic_t g_toggle;

static void on_sig(int s)
{
    if (s == SIGUSR1) {
        g_toggle = 1;
    } else {
        g_stop = 1;
    }
}

static uint64_t mono_us(void)
{
    struct timespec ts;
    (void)clock_gettime(CLOCK_MONOTONIC, &ts);
    return (uint64_t)ts.tv_sec * 1000000u + (uint64_t)ts.tv_nsec / 1000u;
}

static uint64_t p_now(void *c)
{
    return mono_us() - ((sim_t *)c)->t0_us;
}

static int p_send(void *c, const uint8_t *b, size_t n)
{
    sim_t *s = (sim_t *)c;
    ssize_t r = sendto(s->fd, b, n, MSG_DONTWAIT, (const struct sockaddr *)&s->peer, sizeof(s->peer));
    return (r == (ssize_t)n) ? 0 : -1;
}

static int p_recv(void *c, uint8_t *b, size_t cap)
{
    ssize_t r = recv(((sim_t *)c)->fd, b, cap, MSG_DONTWAIT);
    if (r < 0) {
        return (errno == EAGAIN || errno == EWOULDBLOCK) ? 0 : -1;
    }
    return (int)r;
}

static uint32_t p_gpio_read(void *c)
{
    return ((sim_t *)c)->pins;
}

static void p_gpio_write(void *c, uint32_t mask, uint32_t value)
{
    sim_t *s = (sim_t *)c;
    s->outputs = (s->outputs & ~mask) | (value & mask);
    (void)fprintf(stderr, "[rpu] outputs now 0x%08x\n", (unsigned)s->outputs);
}

static void p_log(void *c, zl_severity_t sev, const char *msg)
{
    static const char *const names[] = {"DEBUG", "INFO", "WARN", "ERROR", "FATAL"};
    const sim_t *s = (const sim_t *)c;
    if (s->quiet && sev < ZL_SEV_WARN) {
        return;
    }
    (void)fprintf(stderr, "[rpu] %-5s %s\n", names[(unsigned)sev <= 4u ? (unsigned)sev : 4u], msg);
}

static uint32_t p_heap(void *c)
{
    (void)c;
    return 65536u;
}

static uint8_t p_tasks(void *c, zl_task_info_t *out, uint8_t max)
{
    (void)c;
    if (max < 2u) {
        return 0u;
    }
    (void)snprintf(out[0].name, sizeof(out[0].name), "link");
    out[0].stack_hwm_words = 400u;
    out[0].runtime_pct = 3u;
    (void)snprintf(out[1].name, sizeof(out[1].name), "io");
    out[1].stack_hwm_words = 300u;
    out[1].runtime_pct = 5u;
    return 2u;
}

static void usage(const char *a0)
{
    (void)fprintf(stderr,
                  "usage: %s --bind PATH --peer PATH [--toggle-ms N] [--runtime-s N] [--quiet]\n"
                  "  SIGUSR1 toggles simulated input pin 0; SIGTERM/SIGINT exit cleanly.\n",
                  a0);
}

int main(int argc, char **argv)
{
    static const struct option opts[] = {{"bind", required_argument, NULL, 'b'},
                                         {"peer", required_argument, NULL, 'p'},
                                         {"toggle-ms", required_argument, NULL, 't'},
                                         {"runtime-s", required_argument, NULL, 'r'},
                                         {"quiet", no_argument, NULL, 'q'},
                                         {"help", no_argument, NULL, 'h'},
                                         {NULL, 0, NULL, 0}};
    const char *bind_path = NULL;
    const char *peer_path = NULL;
    long toggle_ms = 0;
    long runtime_s = 0;
    sim_t sim;
    struct sockaddr_un me;
    zl_engine_t eng;
    zl_engine_cfg_t ec;
    zl_ports_t ports;
    uint64_t next_io_us;
    uint64_t next_toggle_us = 0;
    uint64_t end_us = 0;
    int c;

    memset(&sim, 0, sizeof(sim));
    while ((c = getopt_long(argc, argv, "b:p:t:r:qh", opts, NULL)) != -1) {
        switch (c) {
        case 'b':
            bind_path = optarg;
            break;
        case 'p':
            peer_path = optarg;
            break;
        case 't':
            toggle_ms = strtol(optarg, NULL, 10);
            break;
        case 'r':
            runtime_s = strtol(optarg, NULL, 10);
            break;
        case 'q':
            sim.quiet = true;
            break;
        default:
            usage(argv[0]);
            return (c == 'h') ? 0 : 2;
        }
    }
    if (bind_path == NULL || peer_path == NULL || strlen(bind_path) >= sizeof(me.sun_path) ||
        strlen(peer_path) >= sizeof(sim.peer.sun_path)) {
        usage(argv[0]);
        return 2;
    }

    sim.fd = socket(AF_UNIX, SOCK_DGRAM | SOCK_CLOEXEC, 0);
    if (sim.fd < 0) {
        perror("socket");
        return 1;
    }
    memset(&me, 0, sizeof(me));
    me.sun_family = AF_UNIX;
    (void)snprintf(me.sun_path, sizeof(me.sun_path), "%s", bind_path);
    (void)unlink(bind_path);
    if (bind(sim.fd, (struct sockaddr *)&me, sizeof(me)) != 0) {
        perror("bind");
        return 1;
    }
    sim.peer.sun_family = AF_UNIX;
    (void)snprintf(sim.peer.sun_path, sizeof(sim.peer.sun_path), "%s", peer_path);

    (void)signal(SIGINT, on_sig);
    (void)signal(SIGTERM, on_sig);
    (void)signal(SIGUSR1, on_sig);

    sim.t0_us = mono_us();
    memset(&ports, 0, sizeof(ports));
    ports.ctx = &sim;
    ports.now_us = p_now;
    ports.send = p_send;
    ports.recv = p_recv;
    ports.gpio_read = p_gpio_read;
    ports.gpio_write = p_gpio_write;
    ports.log = p_log;
    ports.free_heap = p_heap;
    ports.task_info = p_tasks;

    memset(&ec, 0, sizeof(ec));
    ec.fw_version.major = ZION_RPU_VERSION_MAJOR;
    ec.fw_version.minor = ZION_RPU_VERSION_MINOR;
    ec.fw_version.patch = ZION_RPU_VERSION_PATCH;
    ec.build = ZION_RPU_BUILD_ID "-sim";
    ec.boot_id = (uint32_t)(mono_us() ^ (uint64_t)getpid());
    ec.capabilities = ZL_CAP_IO_SAMPLING | ZL_CAP_SET_OUTPUT | ZL_CAP_CONFIG | ZL_CAP_STATUS;
    ec.io.input_mask = 0x0000000Fu;
    ec.io.writable_mask = 0x000000F0u;
    ec.io.debounce_samples = 3u;
    zl_cfg_defaults(&ec.cfg);

    if (zl_engine_init(&eng, &ec, &ports) != ZL_OK) {
        (void)fprintf(stderr, "engine init failed\n");
        return 1;
    }
    zl_engine_link_up(&eng);

    next_io_us = p_now(&sim);
    if (toggle_ms > 0) {
        next_toggle_us = p_now(&sim) + (uint64_t)toggle_ms * 1000u;
    }
    if (runtime_s > 0) {
        end_us = p_now(&sim) + (uint64_t)runtime_s * 1000000u;
    }

    while (!g_stop && (end_us == 0u || p_now(&sim) < end_us)) {
        uint64_t now = p_now(&sim);
        uint64_t wake_us = zl_engine_next_wake_ms(&eng) * 1000ull;
        uint64_t to_io = (next_io_us > now) ? (next_io_us - now) : 0u;
        uint64_t wait_us = (wake_us < to_io) ? wake_us : to_io;
        struct pollfd pfd = {.fd = sim.fd, .events = POLLIN, .revents = 0};
        int timeout_ms = (int)((wait_us + 999u) / 1000u);

        (void)poll(&pfd, 1, timeout_ms);
        now = p_now(&sim);

        if (g_toggle || (next_toggle_us != 0u && now >= next_toggle_us)) {
            sim.pins ^= 1u;
            g_toggle = 0;
            if (next_toggle_us != 0u) {
                next_toggle_us = now + (uint64_t)toggle_ms * 1000u;
            }
        }
        while (now >= next_io_us) {
            zl_engine_io_tick(&eng);
            next_io_us += eng.io.period_us;
            if (next_io_us + 100000u < now) { /* fell far behind (e.g. suspended): resync */
                next_io_us = now + eng.io.period_us;
            }
        }
        zl_engine_poll(&eng);
    }

    zl_engine_link_down(&eng, "shutdown");
    zl_engine_deinit(&eng);
    (void)close(sim.fd);
    (void)unlink(bind_path);
    return 0;
}
