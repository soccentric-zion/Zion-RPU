# Zion-RPU

Real-time firmware for the Cortex-R5F processor on AMD Kria KV260.

The firmware runs FreeRTOS, reads inputs, drives outputs and exchanges messages with Linux on the same chip. The Linux side is [Zion-APU](https://github.com/soccentric-zion/Zion-APU). Most of the code is a portable C11 library, so you can run it on a PC as a simulator.

## Features

- Periodic task for four inputs and four outputs, with a period of 1 ms or more
- Connection handshake and heartbeat with the Linux side
- Commands to read status, set outputs and change settings
- Fault record that survives a restart
- `zion-rpu-sim`, a PC simulator for developing Zion-APU without a board

## Status

Version 0.1.0. The library is tested on a PC. The Cortex-R5F code has only been compiled against stand-in headers. It has **not been linked with the real AMD libraries or run on a KV260**.

Known gaps:

- **Board libraries are not included.** You must supply the AMD board support package and the OpenAMP glue code.
- **Pin numbers are not confirmed.** Check them against your carrier board before connecting anything.

## Hardware settings

| Item | Value |
|---|---|
| Inputs | MIO 36 to 39 |
| Outputs | MIO 40 to 43 |
| Firmware memory | `0x3ED00000`, 256 KB |
| Shared message buffers | `0x3ED40000`, `0x3ED44000` and `0x3ED48000` |

The Linux device tree must reserve the same memory.

## Quick start

You need Linux, a C compiler, CMake and GNU Make, or Docker.

```bash
git clone https://github.com/soccentric-zion/Zion-RPU.git
cd Zion-RPU
make sim
make test
mkdir -p /tmp/zion
./build/app/host/zion-rpu-sim --bind /tmp/zion/rpu.sock --peer /tmp/zion/apu.sock
```

The simulator waits for Zion-APU to connect. The [Zion-APU README](https://github.com/soccentric-zion/Zion-APU) shows how to run both together. Add `--toggle-ms 500` to make the simulated inputs change.

## Building for the board

Supply the paths to your board support package, OpenAMP glue code and FlatCC runtime:

```bash
make r5 BSP_DIR=<path> GLUE_DIR=<path> FLATCC_RT_DIR=<path>
```

The result is `build-r5/zion-link-rpu.elf`.

## Commands

| Command | Purpose |
|---|---|
| `make` | Build in Docker |
| `make sim` | Build the simulator on the host and show its options |
| `make test` | Run the tests on the host |
| `make sanitize`, `make coverage` | Tests with memory checks or coverage |
| `make lint` | Check the code |
| `make arm-lib` | Build the library for Cortex-R5F |
| `make r5-syntax` | Compile the board code against stand-in headers |
| `make r5` | Build the firmware |
| `make schema-sync` | Compare the message schema with Zion-APU |
| `make docker-test` | Run the tests in Docker |
| `make clean` | Delete build output |

## Testing

`make test` needs no board. `make docker-r5-check` runs the Cortex-R5F compile checks in Docker.

## Repository layout

| Path | Contents |
|---|---|
| `app/` | Board firmware and PC simulator |
| `schema/` | FlatBuffers messages shared with Zion-APU |
| `test/` | Tests that run on the PC |
| `docker/` | Build container |
| `docs/` | Overview and the system diagram |

## How it fits

![How Zion-RPU fits in](docs/diagrams/system.drawio.svg)

The firmware talks to Zion-APU over RPMsg with FlatBuffers messages. meta-zion packages it into the image, and Zion-Deploy can copy it to a board over SSH.

## Documentation

- [Getting started](docs/getting-started.md)
- [Overview](docs/overview.md)
- [Changelog](CHANGELOG.md)

## Contributing

See [CONTRIBUTING.md](CONTRIBUTING.md). Report security problems as described in [SECURITY.md](SECURITY.md), not in a public issue.

## License

Dual licensed: AGPL-3.0-only ([LICENSE](LICENSE)) or a [proprietary license](LICENSE-PROPRIETARY.md). Third-party code keeps its own license.
