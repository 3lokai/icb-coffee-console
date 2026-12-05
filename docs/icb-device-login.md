# ICB Coffee Console device login

The ICB website and Console firmware changes must be deployed together. This phase implements device identity only; coffee catalogue, custom coffees, brew association and Beanconqueror are next.

## Pairing
1. ESP32 generates a 256-bit random hex token, persists it in NVS, and POSTs it to https://api.indiancoffeebeans.com/v1/console/device/start (the platform API; the old www /api/console/* routes still proxy there) over verified HTTPS. Server stores its SHA-256 hash, not the token. A separate public 128-bit random pairing code expires in five minutes.
2. Device renders https://www.indiancoffeebeans.com/console/link?code=<code> locally as a QR, with the last six characters as a visual confirmation.
3. The browser uses the existing ICB Supabase login and explicitly approves after comparing the code. Server action derives the user ID from the validated auth session, not from form input. Redis Lua consumes the code and authorizes exactly one device secret.
4. Device polls GET /v1/console/device/session with Authorization: Bearer <token>. Response contains only state, owner UUID and masked account label. Linked session lasts 30 days, no browser refresh token or privileged Supabase key on device.
5. DELETE /v1/console/device/session revokes a session; then the ESP32 erases NVS. /dashboard/console allows revoking all console sessions for the signed-in user without changing web sessions. No network means revocation must be retried; remote revoke can be done through the website.

Uses existing Upstash Redis, not a new Supabase table. Redis loss/eviction causes logout; no DB migration required for this phase. Tokens are scoped to console-specific endpoints, not Supabase Auth or developer API keys. Future private-data APIs must resolve device identity server-side, validate that the account still exists and apply explicit owner filters on every operation. Browser approval relies on Next server action origin checks; deploy behind trusted proxy with sanitized forwarded addresses. Public code is not a bearer credential. NVS is not encrypted on this board, so physical extraction is possible; device tokens expire and can be revoked. Do not log request bodies or Authorization headers.

## Acceptance (not run in remote editor)
- Website: npm run type-check, lint and build. Verify Redis Lua behavior against staging Upstash, including approval race, expiry, revoke-all and Redis outage. Scan-to-login redirect must preserve the code for email and OAuth login. Verify anonymous account cannot approve. No auto-approval on GET; approval requires explicit click.
- Firmware: build with ESP-IDF 6.0.2, public CA bundle and LV_USE_QRCODE enabled in effective sdkconfig; signed OTA uses existing key. Test Settings > Connections > ICB account. Only use HTTPS; reject redirects/untrusted certs. Confirm RTC/NTP is accurate before TLS.
- Verify scan, confirmation, polling, masked account, reboot persistence, cancellation/sign-out, expiry, remote revocation, offline recovery, and wrong-token isolation with two accounts. Ensure a live brew and BLE remain functional during networking. No raw password on screen or token in serial output.
- Production website deployment and physical flashing are not performed by this implementation.

## Hardware results (2026-11-22)
- First try showed "Cannot verify ICB login": mbedTLS allocated only from internal RAM, which LVGL's small allocations had filled. Fixed in e63c3d4 (TLS buffers in PSRAM, failed requests logged).
- Pairing then worked on the board: scan, Google sign-in, approve, Console shows Linked.
- Google sign-in did not return to `/console/link` the first time: Supabase fell back to the Site URL because `/auth/callback?next=…` was not an allowed redirect. The user added `https://www.indiancoffeebeans.com/auth/callback**` to Supabase Redirect URLs. One-scan flow after that change: pending.
- Still pending: reboot persistence, sign-out, expiry, remote revoke, offline recovery, two-account isolation.
