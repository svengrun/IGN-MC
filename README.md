# IGN-MC: Ignition Monitor & Configurator

![Boards: Core2 | CoreS3](https://img.shields.io/badge/boards-Core2%20%7C%20CoreS3-2f7fe0)
![Firmware: GPL-3.0](https://img.shields.io/badge/firmware-GPL--3.0-555)
![Hardware: CERN-OHL-S-2.0](https://img.shields.io/badge/hardware-CERN--OHL--S--2.0-555)
![Docs: CC BY-SA 4.0](https://img.shields.io/badge/docs-CC%20BY--SA%204.0-555)

A cockpit display and setup tool for two Emagair P-Mag electronic
ignitions, built on an M5Stack Core2 v1.3 or CoreS3 / CoreS3 Lite / CoreS3 SE (ESP32 / ESP32-S3, 320x240 touch screen) and a small
adapter board that connects it to both ignitions over RS-232 & tach signals.

<table>
<tr>
<td width="50%" valign="top"><img src="docs/img/screen_emag.png" alt="E-Mag page: advance, rpm, volts, coil bars and the TD" width="320"><br>Live data from both ignitions, with coil bars and the timing divergence alarm</td>
<td width="50%" valign="top"><img src="docs/img/screen_config.png" alt="Config page: settings of both ignitions side by side" width="320"><br>The settings of both ignitions side by side; left / right differences in red</td>
</tr>
</table>

> **Not certified for use in aircraft.** IGN-MC is an experimental project.
> It is not made, endorsed or supported by Emagair (Hartzell Aviation).
> Use it at your own risk.

## What it does

<table>
<tr>
<td width="240" valign="top"><img src="docs/img/td_ok.png" alt="TD 1.5 deg, left leads (green)" width="224"><br><img src="docs/img/td_warn.png" alt="TD 5.1 deg (yellow)" width="224"><br><img src="docs/img/td_alarm.png" alt="CHECK IGNITION banner (red)" width="224"></td>
<td valign="top"><b>Timing divergence (TD)</b><br>Compares the left and right tach pulses and shows how far the two ignitions' timing differs, in crank degrees, as a number and a bar. Above 6° for 2 s it shows a red <b>CHECK IGNITION</b>. Independent of rpm and acceleration, and tolerant of missed pulses and a rough idle.</td>
</tr>
<tr>
<td width="240" valign="top"><img src="docs/img/coil_r34_short.png" alt="Coil bars: right ignition cylinders 3 and 4 in the red" width="224"></td>
<td valign="top"><b>Live data and coil health</b><br>Target advance, rpm (from the tach inputs or the ignitions' own data) and each ignition's supply voltage, plus four coil bars (left and right, cylinders 1/2 and 3/4) for trend monitoring: an open or shorted coil wire shows as a bar in the red.</td>
</tr>
<tr>
<td width="240" valign="top"><img src="docs/img/screen_config_banner.png" alt="Config page: Left not as written banner" width="224"></td>
<td valign="top"><b>Configuration you can trust</b><br>Reads ADV shift, max ADV, max rpm, start delay, tach pulses per revolution, prop angle and firmware revision from both ignitions. Settings are written from the web page, only with the engine stopped and only while the Config page is open on the unit; every value is read back before it is stored. After each power-up the unit checks that the ignitions still hold what it last wrote.</td>
</tr>
<tr>
<td width="240" valign="top"><img src="docs/img/web_not_written.png" alt="Web page: settings table" width="224"></td>
<td valign="top"><b>Wi-Fi web page</b><br>Its own access point <code>IGN-MC-XXXX</code> or your network, at <code>http://ign-mc.local</code>: live state, the settings table with write and read-back, a filterable log viewer, log file downloads from the SD card and firmware upload (installed only after a tap on the unit). No internet needed.</td>
</tr>
<tr>
<td width="240" valign="top"><img src="docs/img/screen_brightness_auto.png" alt="CoreS3 brightness page, Auto" width="224"></td>
<td valign="top"><b>CoreS3 extras</b><br>Automatic screen brightness from its light sensor, held while a hand is near, dimming smoothly down to a dark cockpit. Vibration logging (total, 1x and 2x crank order) from its accelerometer.</td>
</tr>
</table>

And also:

- **Engine lock**: above 50 rpm (tach or ignition data) the Config, Setup and Wi-Fi pages are blocked
  and the display stays on the live data.
- **Logging**: every byte to and from both ignitions plus one tach/TD line a
  second, to the SD card, USB and the web page.
- **Firmware update** from the SD card, from the web page, or over USB with the
  flasher script. A new firmware that doesn't start falls back to the previous one.
- **RPM source**: the tach pulses, the ignitions' data below a set rpm (*Hybrid*, for tachs that
  drop pulses at idle), or the ignitions' data only (no tach wires, no TD).
- **Power**: runs on the aircraft bus (or USB on the bench).

## Hardware

| Part | |
|---|---|
| M5Stack Core2 v1.3, CoreS3, CoreS3 Lite or CoreS3 SE | All four run IGN-MC. They differ in touch buttons, automatic brightness and vibration logging: see the [comparison table](docs/manual.md#21-the-unit) in the manual. The older Core2 (v1.0) and Core2 v1.1 are not supported. |
| Core2 / CoreS3 adapter board | Plugs into the M-Bus of either board. Two RS-232 transceivers, two optocoupled tach inputs, a 5 V buck converter from the aircraft bus, bus-voltage sense. One DA-15 connector to the aircraft. |
| Enclosure | 3D-printable panel adapter that holds the Core2 (or CoreS3) and the adapter board |

<p align="center"><img src="docs/img/wiring.svg" alt="Wiring overview: IGN-MC between the two P-Mags and the aircraft bus" width="640"></p>

Everything needed to order and build the board (Gerbers, BOM, pick-and-place,
schematic, EasyEDA source, ordering settings, DA-15 pinout, power limits) is in
[`adapter-board/`](adapter-board/).
The enclosure is in [`mech/`](mech/).

## Building it

The assembly and installation guide, [`docs/assembly.md`](docs/assembly.md),
takes you through it step by step, with a drawing for each step.
Each release also has it as a PDF.

**What you need:**
- the adapter board, ordered with its SMT parts fitted (J1 and J2 are
  soldered by hand);
- the printed frame (`mech/`);
- an M5Stack Core2 v1.3, CoreS3, CoreS3 Lite or CoreS3 SE;
- the DA-15 connector, the pin header, inserts, screws and rods;
- a soldering iron with a heat-set insert tip.

The full parts and tools list is in section 1 of the guide.

## Getting the firmware

- **Ready-made**: download the `.m5fw` file from the
  [Releases](../../releases) page.
- **Build it yourself**: install [PlatformIO](https://platformio.org/), then
  in this folder run

  ```
  pio run
  ```

  The firmware lands in `firmware/ign-mc-<version>.m5fw`. The version is the
  build time (`YYYY-MM-DD-HHMM`); the device shows it on the Setup page.

## Installing it

- **USB**: the flasher writes a `.m5fw` to every attached unit and checks the
  version it runs afterwards. It sets up its own Python dependencies on the
  first run. See [`flasher/README.md`](flasher/README.md). Easiest for a new
  unit: download `IGN-MC-flasher-<version>.zip` (Core2) or
  `IGN-MC-flasher-cores3-<version>.zip` (CoreS3) from the release, unzip it and
  run `python3 flash_m5.py` in that folder; it flashes the firmware in the zip.

  ```
  cd flasher
  python3 flash_m5.py ../firmware/ign-mc-<version>.m5fw
  ```

- **SD card**: copy the `.m5fw` to the card's root folder, then on the device
  open Setup, pick the file and tap Install.
- **Web page**: Firmware section, choose the file, Install, then tap Install on the unit.

Keep the power on for 15 seconds after the restart: until then the unit goes back to the
previous firmware if it is switched off.

The SD card and web updates need the engine stopped. Each board has its own
firmware file: `ign-mc-<version>.m5fw` for the Core2, `ign-mc-cores3-<version>.m5fw`
for the CoreS3; a file for the other board is refused.

NOTE: The first ever flash of a Core2 or CoreS3 needs to be done via USB.

## Using it

The full user manual is [`docs/manual.md`](docs/manual.md); each release also
has it as a PDF.

Swipe left and right to change pages, or on the Core2 use the three touch buttons
below the screen: left = Brightness, middle = live data, right = Config. Setup and Wi-Fi
are reached by swiping.

| Page | |
|---|---|
| Brightness | Screen brightness (CoreS3: the screen's light, with Auto from its light sensor) |
| E-Mag | Live data and the TD |
| Config | Settings of both ignitions, side by side |
| Setup | Firmware update from SD, log switches, touch sound |
| Wi-Fi | Off / access point / client, QR code to join or open the page |

## Repository layout

```
src/main.cpp          pin config, wiring of the parts, setup() / loop()
                      (BootScreen, VibrationLog next to it)
lib/                  one library per concern:
  Emag/               ignition protocol (no Arduino dependencies), settings poller
  Tach/               tach capture, TD math and monitor, engine lock, rpm source
  UI/                 pages, navigation, gestures, widgets
  Web/  Net/          web server and page, Wi-Fi modes
  Logging/  Storage/  RS-232 log, SD card, firmware install
  Rs232/  Power/  Brightness/  Vibration/  Settings/
tools/                build script, P-Mag simulator, TD bench test,
                      screenshots over USB, manual PDF build, assembly drawings
docs/                 user manual and assembly guide (Markdown, drawings, screenshots)
flasher/              USB flasher
log-analyzer/         log files -> charts (HTML), CSV and a summary on a computer
adapter-board/        adapter board release files
mech/                 enclosure (STEP files and the scripts that generate them)
```

## Tests and tools

- **Host tests** (run on a computer, no hardware needed), for example these two; all of them
  are in [`.github/workflows/build.yml`](.github/workflows/build.yml):

  ```
  c++ -std=c++17 -Ilib/Tach/src lib/Tach/test/host_test.cpp lib/Tach/src/TdCalc.cpp -o /tmp/td_test && /tmp/td_test
  c++ -std=c++17 -Ilib/Emag/src lib/Emag/test/host_test.cpp lib/Emag/src/EmagProtocol.cpp -o /tmp/emag_test && /tmp/emag_test
  ```

- **P-Mag simulator** (`tools/pmag_sim.py`): one simulated ignition on a
  serial port or a virtual port, for testing without an engine, including
  lost commands and a slow power-up. Manual:
  [`tools/pmag_sim.md`](tools/pmag_sim.md).
- **TD bench test** (`tools/td_bench.py`): drives a Rigol DG 900 Pro series two-channel signal
  generator as left and right tach and checks the device's readings: accuracy,
  alarm, missed pulses, jitter, dropouts, sweeps, rough idle, soak and a mag
  check. Manual: [`tools/td_bench.md`](tools/td_bench.md).
- **Log analyzer** (`log-analyzer/`): turns SD card or web log files into an
  interactive chart page, a CSV of all decoded values and a summary (mag checks,
  TD alarms, tach check, volts). Python standard library only; each release has
  it as `IGN-MC-log-analyzer-<version>.zip` with Mac and Windows launchers.
  Manual: section 7.1 of the user manual and
  [`log-analyzer/README.md`](log-analyzer/README.md).
- **Screenshots** (`tools/screenshot.py`): saves the unit's screen as a PNG
  over USB; the pictures in the user manual are made with it. Manual, with how
  each picture is set up: [`tools/screenshot.md`](tools/screenshot.md).
- **GitHub Actions** builds the firmware and runs the host tests on every
  push. Pushing a tag `fw-YYYY-MM-DD-HHMM` publishes a release with that
  firmware, the flasher and log analyzer zips and the manual PDFs.

## License

- Software: GPL-3.0-or-later
- Hardware (board and enclosure): CERN-OHL-S-2.0
- Documentation: CC BY-SA 4.0

Details in [`LICENSING.md`](LICENSING.md); third-party components in
[`THIRD_PARTY_NOTICES.md`](THIRD_PARTY_NOTICES.md).
