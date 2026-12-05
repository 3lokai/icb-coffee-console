## Experimental protocol boundary
The BOOKOO Mini and Ultra vendor specification defines 20-byte `03 0B` measurements, XOR checksum, 24-bit elapsed milliseconds, centigram weight, flow, battery, and the six-byte tare command on service `0x0FFE` (notify `0xFF11`, command `0xFF12`). The protocol code in this branch implements **only the decoder and tare encoder**; `main/scale.c` continues to discover and connect **only Felicita**. It does not provide user-facing BOOKOO compatibility.

**Hardware uncertainty:** The vendor PDF labels sign fields (+/-) but doesn't assign byte values. This parser accepts conservative encodings 0x00, 0x01, ASCII +/- and space, which must be checked against a physical device. It ignores unknown flow signs, rejects unknown weight signs, rejects invalid checksums, and distinguishes 03 0D/0F packets from true weight notifications. Tests construct **synthetic** packets from documented fields, not captured data.

To implement a real driver in a subsequent PR:
1. Discover model-specific advertisements (Mini vs Ultra; do not collapse to a generic BOOKOO name).
2. Find service 0x0FFE and the *different* characteristic handles 0xFF11 (notify) and 0xFF12 (write).
3. Subscribe to FF11, write tare to FF12 and keep connection readiness conditional on a valid decoded frame.
4. Implement opt-in model selection, serial-safe reconnect and data staleness checks. Keep Felicita's current connection behavior intact.
5. Test real zero, negative weight, tare, 60-second stream, disconnect/reconnect, manual fallback, and the full recipe flow on both scale models separately.

**No hardware validation has occurred.** No automatic BLE discovery or default compatibility claims.
