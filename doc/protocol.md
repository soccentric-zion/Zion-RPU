# Zion APU <-> RPU wire protocol

The single contract is [`schema/zion_link.fbs`](../schema/zion_link.fbs). Zion-RPU and
Zion-APU carry byte-identical copies; `make schema-sync` verifies them.

## Framing

- Transport: one OpenAMP RPMsg endpoint named `zion-link`.
- One RPMsg payload carries one FlatBuffers `Envelope` with identifier `ZLNK`.
- Maximum payload: **496 bytes** (512-byte vring buffer minus the 16-byte RPMsg header).
- Protocol version: `ZL_PROTO_VERSION = 1`. Breaking changes bump it; additive
  fields/members are appended at the end only.

## Payloads

| Payload | Direction | RPU handling |
|---|---|---|
| `Hello` | both | validate protocol version, note peer boot id, reply `HelloAck` |
| `HelloAck` | both | mark our Hello acknowledged, record compatibility and peer boot id |
| `Goodbye` | both | log reason and return the link to `Handshake` (without going through `Up`) |
| `Heartbeat` | both | count received heartbeat, track peer sequence gaps |
| `IoSample` | RPU -> APU | ignored by the RPU |
| `SetOutput` | APU -> RPU | validate mask against writable pins; queue outputs for the next I/O tick; reply `Ack` |
| `SetConfig` | APU -> RPU | validate whole request atomically; reconfigure link/I/O/reporting and reschedule heartbeats; reply `Ack` |
| `GetStatus` | APU -> RPU | reply with `Status` reusing the request `msg_id` |
| `Status` | RPU -> APU | ignored by the RPU |
| `Ack` | both | ignored by the RPU |
| `Log` | RPU -> APU | ignored by the RPU |

`Ack.ref_id` echoes the request `msg_id`. Unknown/empty payloads are counted as
`rx_unknown`; buffers failing verification are counted as `rx_invalid`.

## Handshake and liveness

1. When the APU binds the endpoint (RPMsg `is_rpmsg_ept_ready()`), the RPU starts its
   link in `Handshake` and sends `Hello` then the first `Heartbeat`.
2. `Hello` is re-sent every heartbeat period until a `HelloAck` arrives. A `Hello` with
   the wrong protocol version gets `HelloAck(accepted = false)` and sets
   `stats.incompatible_peer`.
3. Any valid decoded message resets the miss window. State machine (identical to APU's
   `LinkMonitor`):

```
Down -> Handshake -> Up <-> Degraded -> Lost -> Handshake ...
```

- one missed period in `Up` -> `Degraded`
- `miss_threshold` consecutive misses -> `Lost`
- a message in `Lost` -> `Handshake`, re-send `Hello`
- `Goodbye` -> `Handshake` directly (no transient `Up`)
- `peer_last_seq` gaps increment `link.seq_gaps`; 2^32 wrap is not a gap
- boot-id change increments `link.peer_restarts` and clears sequence-gap tracking

## Timing and config

Defaults (`zl_cfg_defaults`): heartbeat 1000 ms, miss threshold 3, I/O period 1000 us,
I/O report limit 50 ms. `SetConfig` fields with value `0` are unchanged; accepted ranges:

| Field | Range |
|---|---|
| `heartbeat_period_ms` | 100..60000 |
| `miss_threshold` | 2..20 |
| `io_period_us` | 100..100000 host build, **1000..100000** Cortex-R5F build (1 kHz tick) |
| `io_report_period_ms` | 10..10000 |

Out-of-range request -> `Ack(BadArgument, "value out of range")`, nothing modified.
Accepted `SetConfig` reconfigures the link window, updates `io.period_us` and reschedules
the next heartbeat to `now + heartbeat_period_ms`. On the R5, the I/O task rounds the
period to the nearest 1 ms FreeRTOS tick.

## I/O reporting

The RPU `io` task samples inputs at the configured period, debounces them, and records
edges. While the link is `Up` or `Degraded`, `zl_engine_poll()` sends an `IoSample` when
edges are pending and `io_report_period_ms` has elapsed since the last report, or every
5 s (`ZL_IO_SNAPSHOT_MS`) even with no edges. `IoSample.ts_us` is the RPU microsecond
clock at send time; `sample_seq` increments per sample.

`SetOutput` only accepts bits inside the writable output mask
(`zr_gpio_output_mask()` = bits 4..7 on the R5). A forbidden bit rejects the whole
request with `Ack(NotPermitted, "pin not writable")`. Accepted outputs are driven by the
next `zl_engine_io_tick()`.

## Status

`GetStatus` replies reuse the request's `msg_id` and carry: role, uptime, link state,
heartbeat tx/rx/missed counters, I/O period/jitter max/overruns, free heap, fault count,
up to 6 task entries (`name`, `stack_hwm_words`, `runtime_pct`), and the active config
(`heartbeat_period_ms`, `miss_threshold`, `io_report_period_ms`).

## Logs

`Log` carries severity and a 47-character (plus NUL) text; the APU logs it with an
`[rpu]` prefix at the matching level. The R5 engine currently logs locally to UART; the
host simulator logs to stderr.
