#pragma once

// Wi-Fi updates and file uploads from scripts/push.py (docs/ota.md). An HTTP server on port 80;
// every request needs the X-Console-Token header matching secrets/push_token at build time.
//   GET  /info          version and running slot
//   POST /firmware      signed app image -> other slot, then restart (refused during a brew)
//   PUT  /files/<path>  write ASSET_DIR/<path> (pictures, recipes); DELETE removes it
//   POST /restart       restart to pick up new files (refused during a brew)
void push_start(void);
// Call once the app has run long enough to trust it; until then a reboot rolls back to the
// previous firmware.
void push_confirm_boot(void);
