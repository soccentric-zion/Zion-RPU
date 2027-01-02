# KV260 bring-up — Zion-RPU

Checklist for building and bringing up the Cortex-R5F firmware on a Kria KV260 (K26 SOM).
The Linux side is [Zion-APU](https://github.com/soccentric-zion/Zion-APU); the PL
reference design is
[Zion-FPGA-Reference-Design](https://github.com/soccentric-zion/Zion-FPGA-Reference-Design).

The portable library and host simulator are tested on the host; the R5 port is compiled
for Cortex-R5F and syntax-checked against stubs only. It has **not** been linked against
the real BSP or run on hardware yet — expect MIO pin, memory-layout and OpenAMP glue
adjustments on the first board pass.

## Required inputs

1. **AMD/Xilinx BSP** for the K26 target (`-DZION_RPU_BSP_DIR=<dir>` with `include/` and
   `lib/` containing `libxil`, `libfreertos`, `libmetal`, `libopen_amp`).
2. **OpenAMP platform glue** (`-DZION_RPU_PLATFORM_GLUE_DIR=<dir>`) from the matching
   embeddedsw openamp example for ZynqMP R5:
   `platform_info.c`, `platform_info.h`, `zynqmp_r5_a53_rproc.c`, `helper.c`.
   This repository supplies `app/xilinx_r5/src/rsc_table.c` and
   `app/xilinx_r5/include/rsc_table.h`, exporting `get_resource_table()` as expected by
   `platform_info.c`. `platform_init()`/`platform_cleanup()` already call
   `init_system()`/`cleanup_system()`; do not call them again.
3. **Target FlatBuffers runtime**: `FLATCC_RT_DIR` containing `libflatccrt.a` cross-built
   from flatcc, a host `flatcc` executable, and flatcc headers
   (`-DFLATCC_EXECUTABLE=... -DFLATCC_INCLUDE_DIR=... -DFLATCC_RT_DIR=...`).
4. **Vitis/AMD `arm-none-eabi` toolchain** matching the BSP (`cmake/toolchain-cortexr5.cmake`
   uses `arm-none-eabi-` and `-mcpu=cortex-r5 -mfpu=vfpv3-d16 -mfloat-abi=hard -marm`).

## Build

```bash
make                                         # host library/simulator/tests (Docker)
make test                                    # unit tests
make arm-lib                                 # cross-compile lib/ with -Werror
make r5-syntax                               # syntax-check the R5 port against stubs
make r5 BSP_DIR=/path/to/bsp GLUE_DIR=/path/to/glue FLATCC_RT_DIR=/path/to/flatcc-rt \
        FLATCC_INC=/path/to/flatcc/include
```

The output is `build-r5/zion-link-rpu.elf` (size printed by the post-build `size` command;
budget 256 KiB image region). Install it as `/lib/firmware/zion-link-rpu.elf` and, if
failover is enabled in Zion-APU, copy a known-good image to
`/lib/firmware/zion-link-rpu.prev.elf`.

The BSP FreeRTOS config must enable `configCHECK_FOR_STACK_OVERFLOW=2` and
`configUSE_MALLOC_FAILED_HOOK=1` for the fault hooks; `configGENERATE_RUN_TIME_STATS=1`
and `INCLUDE_xTaskGetIdleTaskHandle=1` enable CPU-load reporting (otherwise load is 0).

## Memory map and device tree (must all agree)

Single source of truth: `app/xilinx_r5/include/zion_rpu_board.h`; keep `ld/lscript.ld`,
`rsc_table.c` and the Linux device tree/remoteproc reservations aligned:

| Region | Address | Size |
|---|---|---|
| Firmware image (loaded by remoteproc) | `0x3ED00000` | 256 KiB |
| vring TX / notify ID 1 | `0x3ED40000` | 16 KiB |
| vring RX / notify ID 2 | `0x3ED44000` | 16 KiB |
| RPMsg shared buffer pool | `0x3ED48000` | 1 MiB |

- vring alignment `0x1000`, 256 buffers per vring, `VDEV` notify ID 31,
  `VIRTIO_RPMSG_F_NS` advertised.
- RPMsg endpoint name `zion-link`, RPU local address `1024`. The APU config must use
  `rpmsg_dst = 1024` (and default `rpmsg_src = 1025`).
- The Linux remoteproc node must point at the same image address and the reserved-memory
  regions must cover the vrings and shared pool; otherwise the APU/RPU vring addresses
  disagree and the link stays in `handshake`.

## GPIO

Board header defaults (marked CONFIRM — verify against the carrier schematic and your
device tree):

- inputs: MIO 36, 37, 38, 39 -> input bits 0..3
- outputs: MIO 40, 41, 42, 43 -> output bits 4..7 (APU writable mask `0xF0`)
- debounce: 5 samples (`ZION_RPU_GPIO_DEBOUNCE_SAMPLES`)
- pins must be assigned to the RPU domain (not owned by Linux) in the device tree/XPPU.
- `zr_gpio_init()` drives outputs low and enables them; inputs are read through
  `XGpioPs_ReadPin()`/`WritePin()` in the I/O task.

## Clock / PMU

`ZION_RPU_CPU_HZ` defaults to `533333333` (CONFIRM for your design). `time_init()` enables
the PMU cycle counter; `now_us()` extends the 32-bit counter to 64 bits, so it must be
called at least once per ~8 s (the 1 ms I/O task guarantees this).

## Boot and verification

Boot log on the PS UART should print the firmware banner, any previous `.noinit` fault
record, and the OpenAMP/engine messages. With Zion-APU running:

```bash
# on the APU
zion-apuctl status
zion-apuctl rpu-status
zion-apuctl set-output 0x30 0x10
zion-apuctl set-config io_us=1000
```

Expected RPU-side log lines include `link: endpoint bound, handshake started`,
`rx Hello role=1 ...`, `rx Heartbeat seq=...`, and `rx Goodbye` on APU shutdown.
`Status.faults` reflects the persistent fault count; a crash parks the core in `wfi` and
the APU's heartbeat deadline triggers failover if `[remoteproc] manage = true`.

## Troubleshooting

| Symptom | Check |
|---|---|
| ELF link fails on `get_resource_table` | use this repo's `rsc_table.c` + `rsc_table.h`, not the example's `rsc_table.c`; check GLUE_DIR supplies `platform_info.c/h` |
| Link stays `handshake` | endpoint name/address match (`zion-link`, 1024), vring/image addresses match device tree, IPI interrupts wired, resource table visible in ELF `.resource_table` |
| `SetConfig` with `io_us < 1000` rejected | R5 build enforces 1000..100000 us because the FreeRTOS tick is 1 kHz |
| I/O period jitter is large | period is rounded to the nearest ms tick; use a multiple of 1000 us for exact timing. Faster than 1 ms requires a hardware-timer-driven task |
| No UART output / hangs | check exception handlers were enabled, stack sizes in `lscript.ld`, and FreeRTOS heap (`_HEAP_SIZE`) |
| Abort hook never prints | confirm `Xil_ExceptionInit()`/`Xil_ExceptionEnable()` ran (done in `zr_fault_init()`) and the BSP vector table is linked (`ENTRY(_vector_table)`) |
