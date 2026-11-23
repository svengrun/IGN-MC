# IGN-MC flasher

Flashes IGN-MC (Ignition Monitor & Configurator) firmware to M5Stack Core2s
over USB and checks the version they run afterwards.

```
cd flasher
python3 flash_m5.py ../firmware/ign-mc-2026-11-11-1051.m5fw
```

Firmware files: your own builds in `firmware/`, or a release from the
repository's GitHub Releases page.

**Release zip:** each release also has `IGN-MC-flasher-<version>.zip`: this
folder with that release's `.m5fw` already in it. Unzip it, connect the Core2
over USB and run, inside the unzipped folder:

```
python3 flash_m5.py
```

Without a file name the script flashes the one `.m5fw` next to it.

- One Core2 attached: it is flashed. Several: you pick one, or `a` for all.
- `--port /dev/cu.usbserial-...` flashes that port, `--all` flashes every Core2.
- `--list` shows the attached Core2s and the firmware they run.
- `--baud 115200` if 460800 (the default) gives errors; the script also
  retries at 115200 by itself.

Steps per Core2: ask the running version, write bootloader, partition table,
OTA selector and app (esptool shows the progress), wait for the restart, ask
the version again and compare it with the one inside the file. Each Core2
ends with OK, FAILED or NOT VERIFIED.

Only USB serial ports of Core2s are used (CH9102 1A86:55D4, CP2104 10C4:EA60),
so the RS-232 adapters are never touched. Opening a Core2's port restarts it.

CoreS3, not the CoreS3 SE (`cores3` branch, built with `pio run -e m5stack-cores3`,
`firmware/ign-mc-cores3-<version>.m5fw`): the board is taken from the image header
(chip ESP32 or ESP32-S3), and only ports of that kind are used (ESP32-S3 USB
serial / JTAG 303A:1001). No driver needed; opening its port doesn't restart it.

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
  older macOS) need the WCH CH9102 driver (Core2 v1.1 and most v1.0) or the
  Silicon Labs CP210x driver (early v1.0). The script says so when it finds no
  Core2.
