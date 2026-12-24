# Zion-RPU architecture

Zion-RPU is the real-time half of the Zion APU <-> RPU link for the AMD Zynq UltraScale+
K26 SOM (Cortex-R5F, FreeRTOS). It contains a portable C11 protocol library, a host
simulator for development, and the Cortex-R5F firmware port.

## Layout

| Path | Purpose |
|---|---|
| `lib/` | Portable `zion_rpu_lib`: codec, link FSM, I/O sampler, config, protocol engine |
| `app/host/` | `zion-rpu-sim`: the same engine over a Unix datagram socket, paired with APU `--transport sim` |
| `app/xilinx_r5/` | Cortex-R5F firmware: FreeRTOS tasks, OpenAMP RPMsg port, GPIO, UART log, fault capture, resource table, linker script, compile-check stubs |
| `schema/` | `zion_link.fbs` (identical to Zion-APU's copy; checked by `make schema-sync`) |
| `test/` | Dependency-free unit tests (codec, malformed/fuzz, FSM, I/O, config, engine with fake ports) |
| `scripts/` | ARM cross-compile, R5 syntax check, schema sync |
| `doc/` | Architecture, protocol, KV260 bring-up |

## Portable library

- `zl_codec.c`: flatcc-backed FlatBuffers encode/decode. Decoding verifies the envelope
  (bounds, offsets, `ZLNK` identifier, union value) before copying fields into `zl_msg_t`.
  Strings are truncated to fixed field sizes and always NUL-terminated. Misaligned input
  is copied to an aligned buffer first. The encoder reuses one builder; `zl_codec_warmup()`
  encodes worst-case messages at start-up so steady-state operation does not allocate.
- `zl_link.c`: link liveness state machine shared with the APU side
  (`Down -> Handshake -> Up <-> Degraded -> Lost -> Handshake`).
- `zl_io.c`: pure debouncer/edge capture/timing statistics; no hardware access.
- `zl_cfg.c`: atomic `SetConfig` validation with range constants.
- `zl_engine.c`: OS-independent engine. Platform supplies `zl_ports_t` (clock, send/recv,
  GPIO read/write, log, heap, load, task info, optional lock/unlock). The platform drives
  two entry points: `zl_engine_io_tick()` from the fixed-rate I/O task and
  `zl_engine_poll()` from the link task.

## Cortex-R5F firmware

Three FreeRTOS tasks/roles:

| Task | Priority | Period / wake | Work |
|---|---|---|---|
| `io` | 6 (highest) | configured `io_period_us` (default 1 ms) | sample pins, debounce, drive pending outputs via `zl_engine_io_tick()` |
| `link` | 4 | `min(next_wake_ms, 100 ms)` | OpenAMP service, `zl_engine_poll()`, handshake/heartbeat/control/status/log |
| console output | serialized | — | `zr_log()` writes UART via a mutex; there is no separate console task |

The engine lock (a mutex) guards the I/O sampler and pending output state shared between
the `io` and `link` tasks. `SetOutput` only records pending outputs; the next `io` tick
applies them, so the link task never blocks on GPIO.

### Boot sequence

1. `zr_fault_init()` copies a valid previous `.noinit` fault record, registers abort /
   prefetch-abort / undefined-instruction handlers and enables the Xilinx exception layer.
2. `time_init()` enables the Cortex-R5 PMU cycle counter; `now_us()` extends it to 64 bits
   and converts with `ZION_RPU_CPU_HZ`.
3. `zr_log_init()`, print firmware banner, report any previous boot fault.
4. `zr_gpio_init()` configures MIO input/output pins; on failure I/O reads as 0.
5. `zl_engine_init()` creates/warm-ups the codec and initialises the link/I/O state.
6. Create `io` and `link` tasks and start the FreeRTOS scheduler.

`link_task` initialises OpenAMP, waits for the APU endpoint to bind, calls
`zl_engine_link_up()`, then polls the engine forever. On a link `Lost` transition it clears
the learned peer address so a restarted APU with a new endpoint address is accepted again.

### Memory layout

`app/xilinx_r5/include/zion_rpu_board.h` is the single source of truth, matched by
`ld/lscript.ld`, `rsc_table.c` and the Linux device tree:

- firmware image `0x3ED00000`, 256 KiB (`ddr_fw` in `lscript.ld`)
- vring TX `0x3ED40000` (16 KiB), vring RX `0x3ED44000` (16 KiB)
- RPMsg shared buffer pool `0x3ED48000`, 1 MiB
- optional ATCM `0x0` / BTCM `0x20000` (64 KiB each)
- default stacks/heap: `_STACK_SIZE 0x4000`, `_HEAP_SIZE 0x10000`, IRQ/FIQ/abort/undef
  1 KiB each, supervisor 2 KiB
- `.noinit` holds the persistent fault record across remoteproc stop/start

The resource table exports `get_resource_table()` (AMD's expected OpenAMP glue symbol),
one `RSC_VDEV` rpmsg device with `VIRTIO_RPMSG_F_NS`, and the two vrings/notify IDs.

### Diagnostics

- `fault.c` writes kind, DFSR/DFAR, IFSR/IFAR, LR, SPSR, task name and a persistent
  count into the `.noinit` record, prints it to UART, then parks the core; the APU's
  heartbeat deadline drives failover. FreeRTOS stack-overflow and malloc-failed hooks use
  the same record.
- `Status.faults` reports the persistent fault count; `Status.tasks` reports the `io` and
  `link` stack high-water marks.
- Host simulator `zion-rpu-sim` logs to stderr and reports synthetic task/heap values.

## Build targets

- `make build` / `make test` — host library, simulator and unit tests
- `make sanitize`, `make coverage`, `make lint`
- `make arm-lib` — compile `lib/` for Cortex-R5F with `-Werror` and print object sizes
- `make r5-syntax` — syntax-check the R5 port against the compile-check stubs
- `make r5 BSP_DIR=... GLUE_DIR=... FLATCC_RT_DIR=...` — real firmware ELF with the AMD
  BSP and OpenAMP platform glue (see `doc/bringup-kv260.md`)
