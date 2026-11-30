# Recipes and SD card

Five basic recipes are bundled in firmware. An original example V60 recipe is in assets/recipes. Use a FAT32 SD card, backing up existing data first. Copy JSON recipes to /coffee/recipes/ on the card.

For optional graphics, put your own transparent PNG brewer images and PNG/JPEG screensaver images under assets/source/brewers and assets/source/saver, respectively. Install Python and Pillow, run python scripts/make-sd-assets.py and copy build-sd/coffee to the card root. Images are optional and not distributed in this preview.

Recipe JSON uses name, brewer, dose (grams), target_water (grams), temperature (Celsius), grind and stages. Pour weights are cumulative. See the example and parser for supported fields. Do not copy protected recipe text or artwork without permission. Firmware validates recipes on load.
