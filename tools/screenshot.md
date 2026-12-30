# Screenshots (`tools/screenshot.py`)

`screenshot.py` saves the screen of the unit (Core2 or CoreS3) as a PNG over USB. The pictures in the user manual
(`docs/img/screen_*.png`, `td_*.png`, `coil_*.png`) are made with it.

## Running it

It needs pyserial; the PlatformIO Python has it.

**One shot**, from the first unit found:

```bash
~/.platformio/penv/bin/python tools/screenshot.py docs/img/screen_config.png
```

**Several shots**, keeping the port open. The script asks for a file name before each shot
(`.png` is added); an empty name ends. Open the page or state on the unit first, then type
the name.

```bash
~/.platformio/penv/bin/python tools/screenshot.py --series docs/img
```

**Part of the screen only**, as x, y, width, height in pixels:

```bash
~/.platformio/penv/bin/python tools/screenshot.py --crop 0,168,224,58 docs/img/td_ok.png
```

| Option | Does |
|---|---|
| `out` | PNG file, or the folder for `--series` |
| `--port PORT` | Serial port. Default: the first unit found (Core2: CH9102 or CP210x USB chip, `/dev/cu.usbserial-*`; CoreS3: its own USB, `/dev/cu.usbmodem*`); if there are several, the others are listed |
| `--series` | Several shots, one file name each |
| `--crop X,Y,W,H` | Save only this part of the 320 × 240 screen (applies to every shot of a series) |

## What happens

1. **Opening the port restarts the unit.** This happens on macOS even with DTR / RTS off,
   on both boards. The script sends `version` until the firmware answers (up to 20 s), then
   waits 2 s more: the startup check answers `version` too, and the shot would show it.
2. **The shot:** the script sends the line `screenshot`. The firmware answers with the screen
   as it is, run-length coded (`sendScreenshot()` in `main.cpp`). One shot takes a few
   seconds at 115200 baud; black areas send fastest.
3. **Colours:** the display reads back 6 bits per colour (0..252), so the script stretches
   them to 0..255.
4. **Output:** the script prints the file name, size and time per shot.

Because of the restart, use `--series` for more than one shot, or for a state that takes
setting up: the port opens once and the unit stays as it is between shots. The firmware
must be 2026-11-14-1927 or newer.

**Opening a page over USB:** the firmware also takes the line `page 1` … `page 6`. It opens
that page as a swipe or touch button would, and answers `OK` or `NO`. A blocked page stays
blocked, and it answers `NO` during the boot check. `screenshot.py` doesn't send it, and while
the script holds the port nothing else can, so touch or swipe on the device instead.

| Page | 1 | 2 | 3 | 4 | 5 | 6 |
|---|---|---|---|---|---|---|
| Name | Brightness | E-Mag | Config | Setup | Wi-Fi | Timing |

## The screens in the manual

Unless noted, each picture is the full screen (320 × 240) and lives in `docs/img/`. The
"How to get it" column says what the unit needs to show. Values given with "e.g." are
suggestions, not necessarily the ones used for the current pictures.

**Tools used for setting up the screens:**
- Two P-Mag simulators (`tools/pmag_sim.py`, see `tools/pmag_sim.md`) give the serial data:
  advance, volts and coils.
- The generator gives the tach rpm and TD, as for `tools/td_bench.py`. The TD always
  comes from the tach inputs, and so does the rpm with the RPM source *Tach pulses* (default).

### Pages and dialogs

| File | Shows | How to get it |
|---|---|---|
| `screen_boot.png` | Startup: "Checking tach..." | The boot check lasts 1.5 s. One way: restart the unit (RST) while `--series` waits for a name, and press Enter at once |
| `screen_boot_paused.png` | Startup paused, with "Start other firmware" | Restart, touch the screen during the boot check, then shoot. Also used in the firmware update section |
| `screen_brightness.png` | Brightness page | Page 1 |
| `screen_brightness_auto.png` | Brightness page on the CoreS3, Auto | Page 1 on a CoreS3, tap Auto |
| `screen_emag.png` | E-Mag page with coil bars | Page 2, both simulators streaming, tach below 2000 rpm |
| `screen_emag_large.png` | E-Mag page without bars, larger values | Page 2, both tachs above 2000 rpm (e.g. 2200) |
| `screen_emag_notach.png` | E-Mag page without the TD row | RPM source *Ignition data* (web page, Configuration) |
| `screen_timing.png` | Timing page, a preset running | Timing presets set up and switching allowed (5.6), button colours green / purple, both simulators streaming at 1800 rpm, generator on and phases aligned (engine running), page 6, switch to the second preset |
| `screen_timing_failed.png` | Timing page after a failed switch | As above with a preset running, `drop=9` on the right simulator, then tap BASE |
| `screen_config.png` | Config page | Page 3, both simulators connected with the same settings, stored as BASE, engine stopped (tach 0) |
| `screen_config_nobase.png` | "No BASE stored" banner | After a factory reset, both simulators with the same settings |
| `screen_config_banner.png` | "Left not on BASE" banner, "BASE X" under the value | Store BASE, then change `n` on the left simulator |
| `screen_setup.png` | Setup page | Page 4, with an SD card holding `.m5fw` files |
| `screen_wifi.png` | Wi-Fi page | Page 5, access point on. **Pixelate the password and the QR code before committing** |
| `screen_install_sd.png` | Install from SD: file, new and running version | Setup page: select a file, tap Install |
| `screen_install_web.png` | A web upload waiting for Install on the unit | Upload a firmware on the web page |
| `screen_install_older.png` | "Install OLDER firmware?" | Select a version older than the running one, confirm the first question. The current picture is an older shot; the row label left of the dialog was taken from `screen_config.png` |

### Web page and log analyzer (browser pictures)

These aren't made with `screenshot.py`. They show the real page (`lib/Web/src/WebPage.h`) in headless
Chrome at twice the size, served by a small local server that answers `/api/state`, `/api/log` and
`/api/logs` with sample data, one card per picture. With a unit at hand, a browser screenshot of its web
page does as well. **Use sample data or a bench log, no one's flight log or network name.**

| File | Shows |
|---|---|
| `web_settings.png` | Page header and Settings, Config page open, adapter rev B |
| `web_not_base.png` | Settings, left max ADV not as BASE |
| `web_presets.png` | Timing presets, two presets |
| `web_power_vibration.png` | Power and Vibration, CoreS3, engine turning |
| `web_log.png` | Log with the Vibration lines hidden |
| `web_log_files.png` | Log files, one being written |
| `web_configuration_1.png`, `web_configuration_2.png` | Configuration with the discrete alert output (adapter rev B) and factory reset: one picture, cut in two above "Screen" |
| `web_lighting_bus.png` | Lighting bus card (adapter rev B) |
| `log_analyzer.png` | `log-analyzer/log_analyzer.py` on a made-up log with two mag checks, view Mag check |

### Coil bars (E-Mag page, 1200 rpm)

All four are full-screen shots. The simulators set the raw coil values: `coil1` = cylinders
1 & 2, `coil2` = 3 & 4. IGN-MC shows raw × 2, and the green band is raw 17.5..37.5.

| File | Shows | Left coil1 / coil2 | Right coil1 / coil2 |
|---|---|---|---|
| `coil_normal.png` | All four green | 24 / 27 | 22 / 25 |
| `coil_l12_open.png` | Left 1 & 2 very low (red): open circuit | **3** / 27 | 22 / 25 |
| `coil_r34_short.png` | Right 3 & 4 very high (red): possible short | 24 / 27 | 22 / **49** |
| `coil_l34_yellow.png` | Left 3 & 4 below green (yellow) | 24 / **15** | 22 / 25 |

One way to set them is
through the control pipe:

```bash
echo coil2=49 > /tmp/right.ctl
```

### TD strips (crop of the E-Mag page)

Each strip is `--crop 0,168,224,58` of the E-Mag page (224 × 58): the TD text and bar.
The generator drives the tachs with CH1 on the left. +2 generator degrees on CH2 gives
−1° TD, so a TD of +X° needs −2X generator degrees on CH2 (after zeroing the reading).

| File | Shows | How to get it |
|---|---|---|
| `td_ok.png` | Green, below 4°: left fires 1.5° earlier | 1200 rpm, TD +1.5° |
| `td_warn.png` | Yellow, 4..6° | 1200 rpm, TD e.g. +5° |
| `td_alarm.png` | Red "CHECK IGNITION" banner: above 6° for 2 s | 1200 rpm, TD e.g. +8°, wait 2 s |
| `td_low.png` | Grey: off below 450 rpm | Both tachs below 450 rpm (e.g. 400) |
| `td_lowrpm.png` | Grey: "TD  low rpm" | RPM source *Hybrid*, both simulators below the set rpm |
| `td_nosignal.png` | Grey: no tach pulses | Both generator outputs off |
| `td_lost.png` | Red: right tach lost | Right output off, left running |
| `td_differ.png` | Red: left / right rpm differ | 1200 / 1400 rpm |

## Tips

- **Hold the state:** the TD needs about 2 s to settle after a change, and the alarm another
  2 s. Shoot once the screen has settled.
- **The shot is taken as the screen is when the line arrives.** Anything that changes during
  the few seconds of sending, such as a changing value, may show half old and half new.
- **Several units connected:** give `--port`. Never use the `BG04*` ports: they are the
  RS-232 adapters for the simulators.
- **Check the result:** open the PNG before committing it, especially `screen_wifi.png`.
