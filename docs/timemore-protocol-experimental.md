# Timemore classic (181D) protocol: experimental, protocol-only

**No hardware validation has occurred. The owner does not own a Timemore scale.** The code in
`main/scale_protocols.c` (`SCALE_PROTO_TIMEMORE`) is a pure decoder and tare encoder.
`main/scale.c` still discovers and connects **only Felicita**. There is no user-facing Timemore
compatibility. Tracking: #7, #9.

## Scope

Timemore ships at least two unrelated BLE protocols in open implementations:

| Generation | Service / notify / command | Framing | In this PR |
| --- | --- | --- | --- |
| "Classic" / Nano (advertises `Timemore Scale`) | `0x181D` / `0x2A9D` / `553F4E49-BF21-4468-9C6C-0E4FB5B17697` | none, 9 bytes | yes |
| Basic 3, DOT (Beanconqueror lists Dot and Basic 4) | `FFF0` / `FFF1` / `FFF2` | `A5 5A` header, CRC16 | no, separate follow-up |

Which retail names ("Black Mirror Basic / Basic 2 / Basic Pro / Nano / Mini") use which
generation is **not documented by any source found**. Only one implementation (Chameleon0ff)
also matches the advertised name `black mirror` to the classic protocol; none of the sources says
this was checked on a Black Mirror. Do not claim any named model works.

## Sources (protocol facts only; no code copied)

| Source | License | What it says |
| --- | --- | --- |
| Beanconqueror `src/classes/devices/timemoreScale.ts` (https://github.com/graphefruit/Beanconqueror) | GPL-3.0 | name contains `timemore scale`; 181D/2A9D/553F4E49...; tare = write `00`; timer start/stop/reset = `08`/`09`/`0A`; weight = int16 LE at bytes 1-2 and again at 5-6, divided by 10 |
| Chameleon0ff/Timemore-Scale-BLE `src/TimemoreClassicScale.h` | none stated | "Classic/Nano"; bit `0x10` of byte 0 = two channels; int32 LE at 1-4 (total) and 5-8 (second), /10; write with response; name `timemore scale` or `black mirror` |
| oMtQB4/Profitec-Move-2.0-BLE-Adapter-Acaia `main/scale/drivers/Timemore.cpp` | MIT | same UUIDs, write with response, tare `00`; reads only int16 LE at bytes 1-2 |
| centurius222/DeLongezzi `lib/esp-arduino-ble-scales/src/scales/timemore.cpp` | NOASSERTION (vendored copy; the library appears to be kstam/esp-arduino-ble-scales, MIT) | 9-byte packets, type byte `0x10`; both weights int32 LE; comment example `10 78 08 00 00 78 08 00 00` = 216.8 g |

The issue (#7) forbids copying GPL-3.0 Beanconqueror source into this Apache-2.0 firmware; the
decoder is written from the format facts above, which are consistent across sources.

## Packet layout implemented

9-byte notification on `0x2A9D`:

| Byte | Meaning |
| --- | --- |
| 0 | `0x10` type/flag (required) |
| 1-4 | channel 1 weight, int32 little-endian, signed, units of 0.1 g |
| 5-8 | channel 2 weight, same encoding (ignored) |

No checksum, no battery, no timer, no flow. Decoded to centigrams (`raw * 10`), unit `g`,
`battery_pct = -1`, `has_flow = false`. Tare: single byte `0x00`, written with response to the
command characteristic. Rejected: any length other than 9, byte 0 not `0x10`, |weight| over 10 kg.
Invalid input leaves the output untouched.

## Tests

`test/scale_protocols_test.c` uses the example quoted in the DeLongezzi source comment (whether it
was an actual capture is not stated), plus **SYNTHETIC** packets for zero and negative weight, and
checks wrong length, bad header, an implausible weight, cross-protocol rejection and the tare byte.

## Uncertain

- Which weight channel is the "scale" weight. Beanconqueror, Chameleon and Profitec use bytes 1-4
  as the main weight; the DeLongezzi library uses bytes 5-8 and calls bytes 1-4 the "dripper"
  weight. This decoder uses bytes 1-4 and does not expose channel 2.
- Whether 16-bit (Beanconqueror, Profitec) or 32-bit (Chameleon, DeLongezzi) is right for bytes
  1-4 on every model; they agree for weights below ~3276 g.
- Whether byte 0 is always `0x10` (Chameleon only tests bit `0x10`; shorter single-channel packets
  may exist and are rejected here).
- Model-to-protocol mapping (see Scope), battery reporting, advertised names, and the
  Basic/DOT framed generation.

## Steps for a real driver

1. Obtain sanitized captures from an owner of the exact model (name, firmware, advertised name,
   GATT table); redact addresses.
2. Discover by service `0x181D` plus name; do not auto-pair unknown devices.
3. Subscribe to `0x2A9D`; write tare to the 553F4E49... characteristic with response.
4. Keep readiness conditional on a valid decoded frame; add stale-data and reconnect handling.
5. Test zero, negative, tare, 60-second stream, disconnect/reconnect, 1-hour idle and a full
   recipe flow; keep Felicita and manual brewing unchanged.
