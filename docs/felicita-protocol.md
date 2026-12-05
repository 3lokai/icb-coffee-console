# Felicita BLE protocol

Source: Beanconqueror `8fd93502` (2026-10-05),
`third_party/beanconqueror/src/classes/devices/felicitaScale.ts` and
`felicita/constants.ts`. Everything here comes from reading that code. Items marked
**pending** have not been observed on our test scale.

## Discovery

- Match: advertised name contains `FELICITA` (case-insensitive). This matches what the
  Sprint 0 scan saw.
- `DEVICE_UUID 07498FB9-…` in constants is unused by Beanconqueror; ignore it.

## GATT

| Role | UUID |
| --- | --- |
| Service | `FFE0` (16-bit) |
| Characteristic (notify + write) | `FFE1` |

The same characteristic carries notifications in and commands out. Beanconqueror uses
write-with-response (`ble.write`); whether write-without-response also works is **pending**.

## Weight notification (18 bytes)

Frames of any other length are dropped.

| Bytes | Meaning |
| --- | --- |
| 0–1 | unknown (probably a header) |
| 2 | sign, ASCII `+` or `-` (**observed**; Beanconqueror ignores it) |
| 3–8 | six ASCII digits, value ×100. Example: `"012345"` → 123.45 |
| 9–10 | ASCII unit; observed `" g"` (space, g). Ounces are probably `oz` |
| 11–14 | unknown; varies between frames with the same weight. Observed: `43 86 36 55`, `43 e3 4f 55` |
| 15 | battery raw value; 129 → 0 %, 158 → 100 % (linear) |
| 16–17 | `0d 0a` (CR LF terminator, **observed**) |

Weight = `sign * int(ascii[3..8]) / 100`. Notifications arrive at **about 14 per second**
(14.0–14.2/s measured over 5 s windows, 2026-10-06). Observed frames:

```
01 02 2d 30 30 30 30 32 33 20 67 43 86 36 55 97 0d 0a   "-000023 g"  -0.23 g
01 02 2b 30 30 30 30 30 30 20 67 43 e3 4f 55 97 0d 0a   "+000000 g"   0.00 g
```

## Commands (one byte, written to `FFE1`)

| Byte | Command |
| --- | --- |
| `0x54` `T` | Tare |
| `0x52` `R` | Start timer |
| `0x53` `S` | Stop timer |
| `0x43` `C` | Reset timer |
| `0x42` `B` | Toggle timer |
| `0x44` `D` | Toggle precision |
| `0x55` `U` | Toggle unit g/oz |

Beanconqueror doesn't read the timer state from notifications, so the Console should keep
its own brew timer and treat the scale's timer as display only.

## Connection behaviour

Beanconqueror has no Felicita-specific handshake. It connects, subscribes to `FFE1`
notifications, and that's all. Reconnects are handled generically in
`src/services/coffeeBluetoothDevices/`.

The Console (`main/scale.c`) rescans after any disconnect, and after a scan the stack
ends unexpectedly. If the link stays up but no frame arrives for 10 s (failed subscribe, or
a stream that went quiet), it drops the link itself so the rescan path runs. This is
pending a hardware check: the normal stream must never trip it.

## Still to check on hardware (Sprint 1 prototype)

- [x] Byte 2 sign during a negative reading (`-` observed at -0.23 g)
- [x] Notification rate: about 14 Hz
- [x] Tare via `0x54` from the Console (user-confirmed on hardware, 2026-10-06)
- [x] Second central while the Console is connected: **no.** Beanconqueror (BC dev, Android)
      could not find the scale, and the Console stayed connected at 14 Hz (2026-10-06).
      The scale appears to stop advertising once a client connects.
- [x] Reverse case: BC dev connected first and showing weight. The scale **kept
      advertising**, and the Console connected and got live weight at 14 Hz. BC dev then
      froze with **no disconnect notice**. See `docs/adr-001-scale-topology.md`.
