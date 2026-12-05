# Third-party provenance

- Local Waveshare BSP 3.0.1 override retains its upstream LICENSE and patch notes in components/waveshare__esp32_s3_touch_lcd_4_3c. Preserve notices.
- ESP-IDF, LVGL (including bundled Montserrat fonts), cJSON and managed components are fetched via the component manager. Review their individual licences and applicable notices before binary redistribution.
- Felicita protocol implementation was informed by reading [Beanconqueror](https://github.com/Beanconqueror/Beanconqueror) source. Beanconqueror is GPL-3.0; protocol facts and independently implemented code are distinct from copied implementation. Verify no GPL-derived implementation is included before releasing Apache-licensed binaries; if derived code is found, remove/reimplement it or comply with GPL terms.
- Included at the owner's direction (2026-12-06): bitmap fonts rasterized from Gambetta and Ranade (Indian Type Foundry, via Fontshare) by scripts/gen-fonts.py; ICB brewer artwork and screensaver images; ICB recipes adapted from recipes published by the baristas and roasters named in each file. Redistribution terms for the fonts, and permission for the adapted recipes, remain the owner's to confirm (release checklist).
- Apache-2.0 applies to original project code only; no change to third-party terms. ICB branding/trademarks are not licensed here.
