/**
 * @file ipc_sim.c
 * @brief Host simulator for the RPU IPC benchmark server (pairs with zion-ipc --transport sim).
 * @author sandesh ghimire
 * @copyright (C) SOCCENTRIC LLC
 *
 * Control/data link uses a Unix datagram socket. Shared-memory methods map files under --shm-dir
 * so the APU client can map the same file. IPI methods use a second optional Unix socket.
 */
#define _POSIX_C_SOURCE 200809L
#include <errno.h>
#include <fcntl.h>
#include <getopt.h>
#include <poll.h>
#include <signal.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/mman.h>
#include <sys/socket.h>
#include <sys/stat.h>
#include <sys/un.h>
#include <time.h>
#include <unistd.h>

#include "zion/rpu/zp_server.h"

typedef struct {
    int fd;
    int ipi_fd;
    struct sockaddr_un peer;
    int have_peer;
    struct sockaddr_un ipi_peer;
    int have_ipi_peer;
    char shm_dir[256];
    int have_shm_dir;
    int have_ipi;
} sim_ctx_t;

static volatile sig_atomic_t g_stop;

static void on_sig(int s)
{
    (void)s;
    g_stop = 1;
}

static uint64_t p_now(void *c)
{
    struct timespec ts;
    (void)c;
    (void)clock_gettime(CLOCK_MONOTONIC, &ts);
    return (uint64_t)ts.tv_sec * 1000000ull + (uint64_t)ts.tv_nsec / 1000ull;
}

static int make_dgram_socket(const char *bind_path, struct sockaddr_un *peer, int *have_peer, const char *peer_path)
{
    int fd = socket(AF_UNIX, SOCK_DGRAM | SOCK_CLOEXEC | SOCK_NONBLOCK, 0);
    struct sockaddr_un a;
    if (fd < 0)
        return -1;
    memset(&a, 0, sizeof(a));
    a.sun_family = AF_UNIX;
    if (bind_path == NULL || strlen(bind_path) >= sizeof(a.sun_path)) {
        close(fd);
        return -1;
    }
    strncpy(a.sun_path, bind_path, sizeof(a.sun_path) - 1);
    unlink(bind_path);
    if (bind(fd, (struct sockaddr *)&a, sizeof(a)) != 0) {
        close(fd);
        return -1;
    }
    memset(peer, 0, sizeof(*peer));
    peer->sun_family = AF_UNIX;
    if (peer_path != NULL && strlen(peer_path) < sizeof(peer->sun_path)) {
        strncpy(peer->sun_path, peer_path, sizeof(peer->sun_path) - 1);
        *have_peer = 1;
    } else {
        *have_peer = 0;
    }
    return fd;
}

static int p_send(void *c, const uint8_t *b, size_t n)
{
    sim_ctx_t *s = (sim_ctx_t *)c;
    ssize_t r;
    if (!s->have_peer)
        return -1;
    r = sendto(s->fd, b, n, MSG_DONTWAIT, (const struct sockaddr *)&s->peer, sizeof(s->peer));
    if (r == (ssize_t)n)
        return 0;
    return -1;
}

static int p_recv(void *c, uint8_t *b, size_t cap)
{
    sim_ctx_t *s = (sim_ctx_t *)c;
    ssize_t r = recv(s->fd, b, cap, MSG_DONTWAIT);
    if (r < 0)
        return (errno == EAGAIN || errno == EWOULDBLOCK) ? 0 : -1;
    return (int)r;
}

static int p_ipi_send(void *c, const uint8_t *b, size_t n)
{
    sim_ctx_t *s = (sim_ctx_t *)c;
    ssize_t r;
    if (!s->have_ipi_peer)
        return -1;
    r = sendto(s->ipi_fd, b, n, MSG_DONTWAIT, (const struct sockaddr *)&s->ipi_peer, sizeof(s->ipi_peer));
    return (r == (ssize_t)n) ? 0 : -1;
}

static int p_ipi_recv(void *c, uint8_t *b, size_t cap)
{
    sim_ctx_t *s = (sim_ctx_t *)c;
    ssize_t r = recv(s->ipi_fd, b, cap, MSG_DONTWAIT);
    if (r < 0)
        return (errno == EAGAIN || errno == EWOULDBLOCK) ? 0 : -1;
    return (int)r;
}

static void p_log(void *c, int level, const char *msg)
{
    (void)c;
    (void)level;
    (void)fprintf(stderr, "[rpu-ipc] %s\n", msg);
}

static int p_map_shm(void *c, uint32_t method, size_t size, void **out)
{
    const sim_ctx_t *s = (const sim_ctx_t *)c;
    char path[512];
    int fd;
    void *p;
    struct stat st;
    if (!s->have_shm_dir)
        return -1;
    (void)snprintf(path, sizeof(path), "%s/%s.shm", s->shm_dir, zp_method_name(method));
    fd = open(path, O_RDWR | O_CREAT | O_CLOEXEC, 0666);
    if (fd < 0)
        return -1;
    if (fstat(fd, &st) != 0) {
        close(fd);
        return -1;
    }
    if ((size_t)st.st_size < size) {
        if (ftruncate(fd, (off_t)size) != 0) {
            close(fd);
            return -1;
        }
    }
    p = mmap(NULL, size, PROT_READ | PROT_WRITE, MAP_SHARED, fd, 0);
    close(fd);
    if (p == MAP_FAILED)
        return -1;
    *out = p;
    return 0;
}

static void p_unmap_shm(void *c, uint32_t method, void *ptr, size_t size)
{
    (void)c;
    (void)method;
    if (ptr != NULL)
        (void)munmap(ptr, size);
}

static void p_caps(void *c, uint32_t method, zp_method_caps_t *out)
{
    const sim_ctx_t *s = (const sim_ctx_t *)c;
    memset(out, 0, sizeof(*out));
    switch (method) {
    case ZP_METHOD_IPI_IRQ:
    case ZP_METHOD_IPI_POLL:
        if (s->have_ipi) {
            out->available = true;
            out->max_payload = 4u;
            out->flags = (method == ZP_METHOD_IPI_IRQ) ? ZP_FLAG_IRQ : ZP_FLAG_POLLED;
        } else {
            (void)snprintf(out->reason, sizeof(out->reason),
                           "IPI backend not configured in sim (--ipi-bind/--ipi-peer)");
        }
        break;
    case ZP_METHOD_IPI_MSG:
        if (s->have_shm_dir) {
            out->available = true;
            out->max_payload = 64u;
            out->flags = ZP_FLAG_POLLED | (s->have_ipi ? ZP_FLAG_DOORBELL : 0u);
        } else {
            (void)snprintf(out->reason, sizeof(out->reason), "no --shm-dir configured for IPI ring simulation");
        }
        break;
    case ZP_METHOD_OCM:
    case ZP_METHOD_TCM:
    case ZP_METHOD_DDR:
        if (s->have_shm_dir) {
            out->available = true;
            out->max_payload = ZP_MAX_PAYLOAD;
            out->flags = ZP_FLAG_POLLED;
        } else {
            (void)snprintf(out->reason, sizeof(out->reason),
                           "no --shm-dir configured for shared-memory method simulation");
        }
        break;
    case ZP_METHOD_RPMSG:
        out->available = true;
        out->max_payload = 496u - ZP_HDR_SIZE;
        break;
    case ZP_METHOD_LIBMETAL:
        (void)snprintf(out->reason, sizeof(out->reason),
                       "libmetal host simulation not linked (libmetal/UIO mapping TODO verify on target)");
        break;
    case ZP_METHOD_BRAM:
        (void)snprintf(out->reason, sizeof(out->reason),
                       "PL BRAM not present in Zion reference design (projects/zion/ip.list empty)");
        break;
    case ZP_METHOD_AXI_MAILBOX:
        (void)snprintf(out->reason, sizeof(out->reason),
                       "PL AXI Mailbox not present in Zion reference design (no IP/address/IRQ in address-map.md)");
        break;
    case ZP_METHOD_AXIS_FIFO:
        (void)snprintf(out->reason, sizeof(out->reason),
                       "PL AXI Stream FIFO not instantiated in Zion reference design (axis_fifo not in projects/zion)");
        break;
    case ZP_METHOD_AXI_DMA:
        (void)snprintf(
            out->reason, sizeof(out->reason),
            "PL AXI DMA not present in Zion reference design (DMA window 0xA0010000 reserved, CAPS.DMA_PRESENT=0)");
        break;
    default:
        (void)snprintf(out->reason, sizeof(out->reason), "unknown method");
        break;
    }
}

int main(int argc, char **argv)
{
    sim_ctx_t ctx;
    zp_server_t server;
    zp_ports_t ports;
    const char *bind_path = "/tmp/zion-ipc-rpu.sock";
    const char *peer_path = "/tmp/zion-ipc-apu.sock";
    const char *ipi_bind = NULL;
    const char *ipi_peer = NULL;
    int runtime_s = 60;
    int c;
    static const struct option opts[] = {
        {"bind", required_argument, NULL, 'b'},     {"peer", required_argument, NULL, 'p'},
        {"shm-dir", required_argument, NULL, 's'},  {"ipi-bind", required_argument, NULL, 'i'},
        {"ipi-peer", required_argument, NULL, 'j'}, {"runtime-s", required_argument, NULL, 'r'},
        {"help", no_argument, NULL, 'h'},           {NULL, 0, NULL, 0}};
    memset(&ctx, 0, sizeof(ctx));
    while ((c = getopt_long(argc, argv, "b:p:s:i:j:r:h", opts, NULL)) != -1) {
        switch (c) {
        case 'b':
            bind_path = optarg;
            break;
        case 'p':
            peer_path = optarg;
            break;
        case 's':
            (void)snprintf(ctx.shm_dir, sizeof(ctx.shm_dir), "%s", optarg);
            ctx.have_shm_dir = 1;
            break;
        case 'i':
            ipi_bind = optarg;
            break;
        case 'j':
            ipi_peer = optarg;
            break;
        case 'r':
            runtime_s = atoi(optarg);
            break;
        case 'h':
            (void)fprintf(stderr,
                          "usage: %s --bind PATH --peer PATH [--shm-dir DIR] "
                          "[--ipi-bind PATH --ipi-peer PATH] [--runtime-s N]\n",
                          argv[0]);
            return 0;
        default:
            return 2;
        }
    }
    signal(SIGINT, on_sig);
    signal(SIGTERM, on_sig);
    ctx.fd = make_dgram_socket(bind_path, &ctx.peer, &ctx.have_peer, peer_path);
    if (ctx.fd < 0) {
        perror("bind control socket");
        return 1;
    }
    ctx.ipi_fd = -1;
    if (ipi_bind != NULL) {
        ctx.ipi_fd = make_dgram_socket(ipi_bind, &ctx.ipi_peer, &ctx.have_ipi_peer, ipi_peer);
        if (ctx.ipi_fd >= 0)
            ctx.have_ipi = 1;
    }
    memset(&ports, 0, sizeof(ports));
    ports.ctx = &ctx;
    ports.now_us = p_now;
    ports.send = p_send;
    ports.recv = p_recv;
    ports.log = p_log;
    ports.map_shm = p_map_shm;
    ports.unmap_shm = p_unmap_shm;
    ports.caps = p_caps;
    if (ctx.have_ipi && ctx.ipi_fd >= 0) {
        ports.ipi_send = p_ipi_send;
        ports.ipi_recv = p_ipi_recv;
    }
    zp_server_init(&server, &ports);
    {
        uint64_t end = p_now(NULL) + (uint64_t)(unsigned)(runtime_s > 0 ? runtime_s : 0) * 1000000ull;
        for (;;) {
            struct pollfd pfd[2];
            int nfds = 1;
            pfd[0].fd = ctx.fd;
            pfd[0].events = POLLIN;
            if (ctx.have_ipi && ctx.ipi_fd >= 0) {
                pfd[1].fd = ctx.ipi_fd;
                pfd[1].events = POLLIN;
                nfds = 2;
            }
            (void)poll(pfd, (nfds_t)nfds, 0);
            zp_server_poll(&server);
            if (g_stop)
                break;
            if (runtime_s > 0 && p_now(NULL) >= end)
                break;
            {
                struct timespec ts;
                ts.tv_sec = 0;
                ts.tv_nsec = 100000L;
                (void)nanosleep(&ts, NULL);
            }
        }
    }
    close(ctx.fd);
    unlink(bind_path);
    if (ctx.ipi_fd >= 0) {
        close(ctx.ipi_fd);
    }
    return 0;
}
