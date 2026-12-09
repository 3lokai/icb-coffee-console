# Timemore protocols (classic 181D and framed A5 5A): experimental, protocol-only

**No hardware validation has occurred. The owner does not own a Timemore scale.** The code in
`main/scale_protocols.c` (`SCALE_PROTO_TIMEMORE`, `SCALE_PROTO_TIMEMORE_FRAMED`) is a pure decoder and tare encoder.
`main/scale.c` still discovers and connects **only Felicita**. There is no user-facing Timemore
compatibility. Tracking: #7, #9.

## Scope

Timemore ships at least two unrelated BLE protocols in open implementations:

| Generation | Service / notify / command | Framing | In this PR |
| --- | --- | --- | --- |
| "Classic" / Nano (advertises `Timemore Scale`) | `0x181D` / `0x2A9D` / `553F4E49-BF21-4468-9C6C-0E4FB5B17697` | none, 9 bytes | yes |
| Basic 3, DOT (Beanconqueror lists Dot and Basic 4) | `FFF0` / `FFF1` / `FFF2` | `A5 5A` header, CRC16 | yes, `SCALE_PROTO_TIMEMORE_FRAMED`, see the last section |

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
- Model-to-protocol mapping (see Scope), battery reporting and advertised names of the classic
  generation. The framed generation has its own section below.

## Steps for a real driver

1. Obtain sanitized captures from an owner of the exact model (name, firmware, advertised name,
   GATT table); redact addresses.
2. Discover by service `0x181D` plus name; do not auto-pair unknown devices.
3. Subscribe to `0x2A9D`; write tare to the 553F4E49... characteristic with response.
4. Keep readiness conditional on a valid decoded frame; add stale-data and reconnect handling.
5. Test zero, negative, tare, 60-second stream, disconnect/reconnect, 1-hour idle and a full
   recipe flow; keep Felicita and manual brewing unchanged.

## Framed generation (`A5 5A`, DOT / Basic 3): `SCALE_PROTO_TIMEMORE_FRAMED`

Same status: **no hardware validation; the owner does not own a Timemore scale.** Protocol-only,
`main/scale.c` untouched.

### Sources (facts only; no code copied)

| Source | License | What it says |
| --- | --- | --- |
| Timemore, "Timemore Black Mirror SCALE BLE Protocol" v1.0.3, 2026-06-16 (https://github.com/TIMEMORE-COFFEE/open-scale-protocol) | none stated in the repo | the vendor spec: GATT, frame layout, CRC-16 (called "CRC-16/IBM, poly 0x8005, init 0xFFFF"), commands, weight/flow/timer payload. Lists only the DOT (TES017) |
| vivien22/esp32_timemore_dot (https://github.com/vivien22/esp32_timemore_dot) | MIT | CRC is CRC-16/MODBUS; command frames compared byte for byte with the published ones; notifications carry CRC `00 00`; weight in tenths of a gram; says Basic 3 Link (TES016) uses the same protocol; its own README says not yet run against a real Dot |
| Sofronio/decaid-timemore-dot (https://github.com/Sofronio/decaid-timemore-dot) | none stated | command frames with CRC (tare, timer, unit, battery); firmware leaves notification CRC at `00 00`; weight signed big-endian int32, 0.1 g |
| 54vanya/open-scales (https://github.com/54vanya/open-scales) | GPL-3.0 (read for facts only) | CRC-16/MODBUS, big-endian in frame; says tested on a real DOT (firmware v1.0.4), real DOT sends zero CRC; model codes TES015 ESPRO, TES016 Basic 3, TES017 DOT (the latter two untested there); negative weight `FFFFFFF6` = -1.0 g |
| Sofronio/dot-scale-mate (https://github.com/Sofronio/dot-scale-mate) | none stated | weight frame layout as above; "Basic 3 validates the CRC of incoming frames; DOT does not" (code comment) |

The vendor spec's "CRC-16/IBM" label is ambiguous (IBM/ARC normally starts at 0). Every
implementation, and the published command frames, use the MODBUS variant below.

### Transport

Service `0xFFF0`; notify `0xFFF1`; write without response `0xFFF2`. Advertising manufacturer data
holds broadcast type and device type (`01` = DOT TES017). Device Information (`0x180A`) reports
model `TES017` for the DOT. Advertised names reported by third parties: `TIMEMORE_Dot...` (DOT),
`Basic3 Link` (Basic 3). One source says the DOT streams only on an encrypted (bonded, no PIN)
link; the vendor spec does not mention it.

### Frame

All multi-byte fields big-endian:

`A5 5A | opcode (1) | cmd (1) | length (2, payload bytes only) | payload | CRC (2)`

Opcodes: `01` notify, `02` read, `03` write. CRC: CRC-16/MODBUS (poly `0xA001` reflected, i.e.
`0x8005` normal, init `0xFFFF`, no final XOR) over every byte before the CRC, stored high byte
first. Check: `A5 5A 03 0D 00 00` -> `64 D1`, matching the published tare frame; the published
unit (`... 06 00 01 00` -> `E8 A7`) and battery query (`... 05 00 00` -> `5A 51`) frames also match.

### Implemented

Weight notification, opcode `01`, cmd `01`, length `0009`, 17 bytes:

| Byte | Meaning |
| --- | --- |
| 0-1 | `A5 5A` |
| 2-3 | `01 01` |
| 4-5 | `00 09` |
| 6-9 | weight, int32 signed, 0.1 g |
| 10-11 | flow, int16, 0.1 g/s (spec: 0-999) |
| 12-13 | timer, uint16 seconds (spec: 0-3599) |
| 14 | overload: 1 if a limit is exceeded, else 0 |
| 15-16 | CRC |

Decoded to centigrams (`raw * 10`), unit `g`, `has_flow = true`, `elapsed_ms = timer * 1000`,
`battery_pct = -1`. Tare: `A5 5A 03 0D 00 00 64 D1` (8 bytes, to `0xFFF2`).

Rejected, leaving the output untouched: length other than 17, wrong header/opcode/cmd/length
field, CRC that is neither `00 00` nor correct, overload byte not 0, timer over 3599, weight
beyond 10 kg. Flow beyond +/-999 keeps the weight and sets `has_flow = false`.

Deliberately not implemented: timer, unit, power off, name, factory reset, forget-device commands;
battery notification (cmd `05`: bars, percent); read responses.

### Uncertain

- CRC on notifications. Two independent sources report a real DOT sends `00 00`; the dot-scale-mate
  comment says a Basic 3 sends a real CRC. The parser accepts either, so it does **not** detect
  corruption of a frame whose CRC field is zero. A real driver should combine this with other checks.
- Unit. The weight frame has no unit field; the spec says oz mode has a 0.01 step and the unit is
  set/notified by cmd `06`, not decoded here. The decoder assumes grams, so a scale left in oz would
  be misread. A real driver must set grams (cmd `06`, `00`) and handle unit notifications.
- Overload semantic: treated as invalid (frame rejected); the spec only says the flag is 1 when a
  positive or negative limit is exceeded. The spec's revision history says the weighing command was
  updated twice (v1.0.0, v1.0.1) and does not say what changed; firmware older than the DOT's v1.0.4
  may differ.
- Flow and timer ranges are the spec's; real scales may exceed them.
- No real non-zero weight capture was found. Tests use a synthetic non-zero frame, and the
  zero-weight frame shape reported by open-scales is not a quoted capture.
- Model coverage. DOT (TES017): vendor spec, plus open-scales reports a real-DOT test (not ours).
  Basic 3 (TES016): reported by third parties only (esp32_timemore_dot, dot-scale-mate; Beanconqueror
  reportedly drives it with the DOT code); not in the vendor spec. ESPRO (TES015): model code only,
  no retail product found. "Basic 4": no source seen. Do not claim any model works.
