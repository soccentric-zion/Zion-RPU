# Getting started with Zion-RPU

## Prerequisites

- Docker usable without sudo, and Make (`make setup` checks this and adds the buildx and compose plugins).
- For the firmware: an AMD/Xilinx BSP and the other inputs in [bring-up](../doc/bringup-kv260.md).
- For `make test`, `sim`, `sanitize`, `coverage` and `lint` (run on the host): CMake and a C toolchain.

## Build

```bash
make               # library, simulator and tests in Docker
make r5 BSP_DIR=<bsp> GLUE_DIR=<glue>   # firmware, see bring-up
```

## Run

```bash
make sim           # build and show simulator help
./build/app/host/zion-rpu-sim --help
```

Pair the simulator with `zion-apud` from Zion-APU. On the board see [bring-up](../doc/bringup-kv260.md).

## Test

```bash
make test
make sanitize
make coverage
make lint
```

## Troubleshooting

See the Troubleshooting section of [doc/bringup-kv260.md](../doc/bringup-kv260.md).
