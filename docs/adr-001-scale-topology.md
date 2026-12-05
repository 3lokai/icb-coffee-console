# ADR-001: Scale topology

Status: **accepted** (user sign-off 2026-10-06). The user's condition: Beanconqueror on the
phone must get the full brew log, with flow charts and graphs.

## Decision

**Option A: the Console owns the Felicita's BLE connection.** Beanconqueror gets brews
afterwards through the `ADD_BREW` QR handoff (ADR-002). It doesn't connect to the scale
while the Console is in use.

## Evidence (2026-10-06, test scale, BC dev on Android)

Spike firmware: `main/ble_test.c`, which connects, subscribes to `FFE1` and rescans after
a disconnect.

1. **Console connected first:** BC dev couldn't find the scale. The Console stayed
   connected at about 14 Hz.
2. **BC dev connected first** and showing weight; then the Console was powered up. The
   scale was still advertising: the Console connected and received live weight at 14 Hz,
   including signed readings. **BC dev then stopped updating and showed no disconnect
   notice.** Its reading froze without any warning.

Neither ordering gives two working clients. In test 2, the second client takes the data
stream and the first fails **silently**. Over a whole brew, that is worse than a clean
refusal.

## Options considered

- **A (chosen):** single owner. Works on hardware today. The Console has to handle
  disconnects and reconnects itself; the prototype already rescans and reconnects.
- **B (Beanconqueror owns the scale):** Beanconqueror has no LAN listener or bridge
  (ADR-002), so it isn't feasible without building one.
- **C (both connected at once):** rejected because of tests 1 and 2.

## Consequences

- Before brewing on the Console, close Beanconqueror's scale connection (or turn the
  phone's Bluetooth off). Otherwise the brew can take over the scale and leave
  Beanconqueror frozen. A Console screen hint should say so.
- Beanconqueror's live flow graph comes from the Console's weight series, carried in
  the handoff's `flow` field (proven with a synthetic trace).
- Sprint 4 implements ADR-002 route 1, with delivery tracking on the Console because the
  handoff doesn't de-duplicate.
- **Acceptance condition:** each Console brew must arrive in Beanconqueror with its full
  weight trace, so the flow graph shows. Size check (simulated 210 s brew with
  ±0.03 g noise, `scripts/bc-handoff.py`): 14 Hz with every sample (2,941 points) is a
  1,404-character URL and fits in one QR code; 2 Hz is 692. Whether the dense
  full-rate QR scans off the 800×480 LCD is **pending**; fall back to downsampling if not.
  The handoff stores weight in 0.1 g steps.
- Not tested: iOS. The user is on Android.
