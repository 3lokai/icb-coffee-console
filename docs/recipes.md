# Recipes and SD card

Five basic recipes are bundled in firmware. assets/recipes holds 15 ICB recipes adapted from published recipes (credited by name) and an original example V60 recipe. Brewer pictures and screensaver images are in assets/source/brewers and assets/source/saver.

Use a FAT32 SD card, backing up existing data first. Install Python and Pillow, run python scripts/make-sd-assets.py and copy build-sd/coffee to the card root. Pictures are optional: without them the Console shows text.

Recipe JSON uses name, brewer, dose (grams), target_water (grams), temperature (Celsius), grind and stages. Pour weights are cumulative. See the example and parser for supported fields. Do not copy protected recipe text or artwork without permission. Firmware validates recipes on load.
