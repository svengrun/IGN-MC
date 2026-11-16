# Third-party notices

The firmware image (`.m5fw`) and the files in `flasher/boot/` contain code
from the components below. Each keeps its own license; the full texts are in
[LICENSES/third-party/](LICENSES/third-party/). All of them can be combined
with this project's GPL-3.0-or-later.

## In the firmware

| Component | Copyright | License | Text |
|---|---|---|---|
| Arduino-ESP32 core (also `flasher/boot/boot_app0.bin`) | Espressif Systems and contributors | LGPL-2.1-or-later | `Arduino-ESP32-LGPL-2.1.txt` |
| ESP-IDF, FreeRTOS port and components (also `flasher/boot/bootloader.bin`, `partitions.bin`) | Espressif Systems (Shanghai) Co., Ltd. and others | Apache-2.0; bundled components under their own permissive licenses (ESP-IDF's `COMPONENT_LICENSES`) | `ESP-IDF-Apache-2.0.txt` |
| M5Unified | Copyright (c) 2021 M5Stack | MIT | `M5Unified-MIT.txt` |
| M5GFX | Copyright (c) 2021 M5Stack | MIT | `M5GFX-MIT.txt` |
| LovyanGFX (inside M5GFX) | lovyan03 and contributors | FreeBSD (BSD-2-Clause) | `LovyanGFX-FreeBSD.txt` |
| QRCode (inside M5GFX) | Copyright (c) 2017 Richard Moore, Copyright (c) 2017 Project Nayuki | MIT | `QRCode-MIT.txt` |
| GFX "Free Fonts" (FreeSans) and GLCD font (inside M5GFX) | Copyright (c) 2012 Adafruit Industries. FreeSans outlines from GNU FreeFont (GPL-3.0-or-later with font exception) | BSD-2-Clause | `Adafruit-GFX-fonts-BSD-2.txt` |
| Fonts 2, 4, 6, 7, 8 (inside M5GFX) | Bodmer (TFT_eSPI) | FreeBSD (BSD-2-Clause) | `TFT_eSPI-fonts-FreeBSD.txt` |
| SdFat | Copyright (c) 2011..2020 Bill Greiman | MIT | `SdFat-MIT.txt` |

## Used but not bundled

These are installed by the user's own tools and are not part of this
repository or of the firmware:

| Component | License | Used by |
|---|---|---|
| esptool | GPL-2.0-or-later | `flasher/flash_m5.py` (installed from PyPI or PlatformIO) |
| pyserial | BSD-3-Clause | `flasher/flash_m5.py`, `tools/tda_bench.py` |
| PlatformIO Core | Apache-2.0 | building the firmware |
| Python | PSF License | all scripts |
