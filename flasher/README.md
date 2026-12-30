# IGN-MC flasher

Flashes IGN-MC (Ignition Monitor & Configurator) firmware to M5Stack Core2 v1.3 and
CoreS3 units over USB and checks the version they run afterwards.

```
cd flasher
python3 flash_m5.py ../firmware/ign-mc-2026-11-11-1051.m5fw
```

Firmware files: your own builds in `firmware/`, or a release from the
repository's GitHub Releases page.

**Release zips:** each release also has one flasher zip per board:
`IGN-MC-flasher-<version>.zip` (Core2) and `IGN-MC-flasher-cores3-<version>.zip`
(CoreS3). Each is this folder with that board's boot files and that release's
`.m5fw` already in it. Unzip the one for your board, connect the unit over USB and
run, inside the unzipped folder:

```
python3 flash_m5.py
```

Without a file name the script flashes the one `.m5fw` next to it.

- One unit attached: it is flashed. Several: you pick one, or `a` for all.
- A port with a CP210x USB chip may be an early Core2 or an RS-232 adapter (maybe wired to
  an ignition). Nothing is sent to it unless you say it is the Core2 (the script asks), pick its
  number or give it with `--port`; `--all`, `a` and `--list` leave it out.
- `--port /dev/cu.usbserial-...` (Core2) or `--port /dev/cu.usbmodem...` (CoreS3)
  flashes that port, `--all` flashes every unit of the image's board. A port that
  isn't a Core2 or CoreS3 USB port (an RS-232 adapter) is refused; `--any-port`
  flashes it anyway.
- `--list` shows the attached units, their board and the firmware they run.
- `--baud 115200` if 460800 (the default) gives errors; the script also
  retries at 115200 by itself.

Steps per unit: ask the running version, write bootloader, partition table,
OTA selector and app (esptool shows the progress), wait for the restart, ask
the version again and compare it with the one inside the file. Each unit
ends with OK, FAILED or NOT VERIFIED.

The board is taken from the image header (chip ESP32 = Core2, ESP32-S3 = CoreS3), and
only USB ports of that board are used, so other devices are left alone (CP210x: see above) and
a file for the other board can't be written:
- Core2: CH9102 1A86:55D4 or CP2104 10C4:EA60 (`/dev/cu.usbserial-*`),
  `firmware/ign-mc-<version>.m5fw`.
- CoreS3, CoreS3 Lite and CoreS3 SE: the ESP32-S3's own USB serial / JTAG 303A:1001
  (`/dev/cu.usbmodem*`), no driver needed, `firmware/ign-mc-cores3-<version>.m5fw`
  (built with `pio run -e m5stack-cores3`).

On macOS opening the port restarts either board.

Firmware answers a `version` line on USB at any time
(`IGN-MC-FW-VERSION:<version>`)

`boot/` holds the bootloader, partition table (default_16MB) and boot_app0
from the PlatformIO build. Copy them again from `.pio/build/m5stack-core2/`
(boot_app0 from the Arduino framework) if the partition table or framework
changes. `boot/esp32s3/` holds the same for the CoreS3 (from
`.pio/build/m5stack-cores3/`; its bootloader goes to 0x0, not 0x1000).

Python: any `python3` (3.7 or newer); nothing to install by hand. If that
Python lacks esptool or pyserial, the script restarts itself under one that
has them:
- `flasher/.venv`, if it exists;
- otherwise PlatformIO's Python, if PlatformIO is installed;
- otherwise it creates `flasher/.venv` and installs esptool and pyserial into
  it from PyPI (first run only, needs internet, about a minute). Delete
  `flasher/.venv` to redo it.

Not covered by the script:
- Python itself. macOS offers to install it (with the command line tools) the
  first time `python3` is run; on Windows get it from python.org and run the
  script with `py flash_m5.py ...`.
- The USB driver. macOS 11 and newer and Linux have it built in. Windows (and
  older macOS) need the WCH CH9102 driver for a Core2; the CoreS3 needs none.
  The script says so when it finds no unit.

## License

The flasher and the firmware are free software: GPL-3.0-or-later. The firmware and the boot files also
contain parts from others under their own licenses. A release zip has the texts with it:
`LICENSE`, `THIRD_PARTY_NOTICES.md` and `LICENSES/third-party/`. The source of each release is at
<https://github.com/svengrun/IGN-MC>, under the tag `fw-<version>`.
