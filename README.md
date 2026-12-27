# Zion-RPU

## Overview

Zion-RPU is the real-time side of the Zion APU to RPU link: FreeRTOS firmware for the Cortex-R5F cores of a Zynq UltraScale+ (Kria KV260 / K26) and the portable C protocol library it is built from. The library also builds into a PC simulator.

## How it fits

![How Zion-RPU fits in](docs/diagrams/system.drawio.svg)

The firmware talks to Zion-APU over RPMsg with FlatBuffers messages. meta-zion packages it into the image, and Zion-Deploy can copy it to a board over SSH.

## Getting started

See [Getting started](docs/getting-started.md).

Background and reference: [docs/overview.md](docs/overview.md).

## License

Dual licensed: AGPL-3.0-only (see [LICENSE](LICENSE)), or a production license for closed-source products (contact info@soccentric.com). Third-party code keeps its own license.
