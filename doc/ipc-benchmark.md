# RPU IPC benchmark service

The RPU side of the APU <-> RPU benchmark app is a portable C11 server (`zp_server`,
`lib/src/ipc/`) with one plugin module per method (`zp_m_*.c`). It speaks the versioned framing
header `lib/include/zion/rpu/zp_proto.h` (byte-identical to Zion-APU's copy) over a second RPMsg
endpoint `zion-bench` (address `1026`, **TODO(verify)**) or the host simulator.

## Host

```bash
make build
./build/app/host/zion-rpu-ipc-sim --bind /tmp/rpu.sock --peer /tmp/apu.sock \
    --shm-dir /tmp/zion-shm --ipi-bind /tmp/ipir.sock --ipi-peer /tmp/ipia.sock
```

The server validates every frame (magic, version, length bounds, CRC32), bounds-checks slots,
uses `__atomic_thread_fence` for ring barriers, and resets session state on START/ABORT. A
client session carries session id; a restarted client or server starts a fresh session.

## R5 firmware integration

- `app/xilinx_r5/src/rpmsg_port.c` creates the second endpoint `zion-bench` on the same
  OpenAMP `rpmsg_device` (`ZP_RPU_EPT_ADDR = 1026`, **TODO(verify)**) and buffers received
  frames.
- `app/xilinx_r5/src/ipc_port.c` wires the portable server to the R5 link task.
- `app/xilinx_r5/src/main.c` polls `zr_ipc_poll()` from the link task alongside
  `zl_engine_poll()`. Existing `zion-link` heartbeat/control behaviour is unchanged.
- Shared-memory methods report `unavailable` on R5 until board addresses are verified and
  `map_shm` is implemented; no address is invented. PL methods report unavailable because the
  reference design has no BRAM/AXI Mailbox/AXIS FIFO/AXI DMA IP.
- IPI methods require the ZynqMP IPI BSP API to be wired into `ports.ipi_send/ipi_recv`
  (**TODO(verify)**).

Untested on hardware: real second RPMsg endpoint creation, OpenAMP notification dispatch for
two endpoints, RPU IPI access, RPU D-cache maintenance for shared rings, and board shared-memory
carve-outs.
