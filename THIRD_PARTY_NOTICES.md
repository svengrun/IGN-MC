# Third-party notices

The firmware image (`.m5fw`), the files in `flasher/boot/` and the built simulator
contain code from the components below. Each keeps its own license; the full texts are in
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

## In the simulator

The simulator (`simulator/`) compiles this project's firmware with M5GFX, so a built one
contains M5GFX, LovyanGFX, QRCode and the fonts from the table above. It has none of
Arduino-ESP32, ESP-IDF, M5Unified and SdFat: `simulator/shim/` stands in for them.

The browser version (`ign-mc-simulator.html`) also contains Emscripten's runtime and
system libraries:

| Component | Copyright | License | Text |
|---|---|---|---|
| Emscripten 7.0.5 (JavaScript runtime, support libraries) | Copyright (c) 2010-2014 Emscripten authors | MIT or University of Illinois/NCSA | `Emscripten-MIT-NCSA.txt` |
| musl (C library) | Copyright (c) 2005-2020 Rich Felker, et al. | MIT | `musl-MIT.txt` |
| libc++, libc++abi, compiler-rt (C++ library, compiler support) | LLVM Project contributors | Apache-2.0 with LLVM exceptions | `LLVM-Apache-2.0-exceptions.txt` |
| dlmalloc (memory allocation) | Doug Lea | Public domain | none needed |

Whoever passes on that file has to pass on these notices and license texts, and the source
(GPL), with it.

## In the board files

| Files | From |
|---|---|
| Symbols, footprints and 3D models of the parts, in the EasyEDA sources and in the boards' STEP files | EasyEDA's part library, under its own terms |
| Part shapes in `adapter-board-revB/assembly/preview_*.svg` | JLCEDA/EasyEDA Official Library, https://lceda.cn/ and https://easyeda.com, under its own terms |

## Used but not bundled

These are installed by the user's own tools and are not part of this
repository or of the firmware:

| Component | License | Used by |
|---|---|---|
| esptool | GPL-2.0-or-later | `flasher/flash_m5.py` (installed from PyPI or PlatformIO) |
| pyserial | BSD-3-Clause | `flasher/flash_m5.py`, the serial scripts in `tools/` |
| PlatformIO Core | Apache-2.0 | building the firmware |
| Emscripten SDK | MIT or University of Illinois/NCSA; its tools under their own licenses | building the simulator's browser version |
| Node.js | MIT; bundled components under their own licenses | tests of the web page and the simulator |
| pandoc, Google Chrome | GPL-2.0-or-later; Google's terms | building the PDFs |
| Python | PSF License | all scripts |
