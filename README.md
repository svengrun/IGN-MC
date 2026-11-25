# IGN-MC: Ignition Monitor & Configurator

A cockpit display and setup tool for two Emagair P-Mag electronic
ignitions, built on an M5Stack Core2 or CoreS3 (ESP32 / ESP32-S3, 320x240 touch screen) and a small
adapter board that connects it to both ignitions over RS-232 & tach signals.

> **Not certified for use in aircraft.** IGN-MC is an experimental project.
> It is not made, endorsed or supported by Emagair (Hartzell Aviation).
> Use it at your own risk.

## What it does

- **Live data from both ignitions**: target advance, rpm (from the tach
  inputs), the ignition's supply voltage and four coil bars (left and right,
  cylinders 1/2 and 3/4).
- **Timing divergence alarm (TDA)**: compares the left and right tach pulses
  and shows how far the two ignitions' timing differs, in crank degrees, as a
  bar and a number. Above 6 deg for 2 s it shows a red "CHECK IGNITION". It's
  independent of rpm and acceleration, and tolerant of missed pulses and a
  rough idle.
- **Configuration**: reads ADV shift, max ADV, max rpm, start
  delay, tach pulses per revolution, prop angle and firmware revision from
  both ignitions, and flags settings where left and right differ. Settings can
  be written from the web page, only with the engine stopped and only while
  the Config page is open on the device.
- **Engine lock**: above 50 rpm the Config, Setup and Wi-Fi pages are blocked
  and the display stays on the live data.
- **Wi-Fi web page** (own access point `IGN-MC-XXXX` or your network,
  `http://ign-mc.local`): live state, settings table with write and read-back
  check, log viewer, firmware upload.
- **Logging**: every byte to and from both ignitions plus one tach/TDA line a
  second, to the SD card, USB and the web page.
- **Firmware update** from the SD card, from the web page, or over USB with the
  flasher script.
- **Power**: runs on the aircraft bus (or USB on the bench). The battery is
  removed for safety, so the unit switches off with aircraft power.
- **CoreS3 extras**: automatic screen brightness from its light sensor, and
  vibration logging (total, 1x and 2x crank order) from its accelerometer.

## Hardware

| Part | |
|---|---|
| M5Stack Core2 or CoreS3 | The CoreS3 has no touch buttons below the screen (swipes only), but it has a light sensor, a proximity sensor and an accelerometer, which the IGN-MC firmware uses for automatic screen brightness (held while a hand is near) and vibration logging |
| Core2 adapter PCBA rev A | Plugs into the M-Bus of either board. Two RS-232 transceivers, two optocoupled tach inputs, a 5 V buck converter from the aircraft bus, bus-voltage sense. One DA-15 connector to the aircraft. |
| Enclosure | 3D-printable panel adapter that holds the Core2 (or CoreS3) and the board |

Everything needed to order and build the board (Gerbers, BOM, pick-and-place,
schematic, EasyEDA source, ordering settings, DA-15 pinout, power limits) is in
[`PCBA/release/Core2_adapter_PCBA_revA/`](PCBA/release/Core2_adapter_PCBA_revA/).
The enclosure is in [`mech/`](mech/).

## Building it

The assembly and installation guide, [`docs/assembly.md`](docs/assembly.md),
takes you through it step by step, with a drawing for each step.
Each release also has it as a PDF.

**What you need:**
- the adapter board, ordered with its SMT parts fitted (J1 and J2 are
  soldered by hand);
- the printed frame (`mech/`);
- an M5Stack Core2 or CoreS3;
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
- **Web page**: Firmware section, choose the file, Upload.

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
| E-Mag | Live data and the TDA |
| Config | Settings of both ignitions, side by side |
| Setup | Firmware update from SD, log switches, touch sound |
| Wi-Fi | Off / access point / client, QR code to join or open the page |

## Repository layout

```
src/main.cpp          pin config, wiring of the parts, setup() / loop()
lib/                  one library per concern:
  Emag/               ignition protocol (no Arduino dependencies), settings poller
  Tach/               tach capture, TDA math and monitor, engine lock
  UI/                 pages, navigation, gestures, widgets
  Web/  Net/          web server and page, Wi-Fi modes
  Logging/  Storage/  RS-232 log, SD card, firmware install
  Rs232/  Power/  Brightness/
tools/                build script, P-Mag simulator, TDA bench test,
                      screenshots over USB, manual PDF build, assembly drawings
docs/                 user manual and assembly guide (Markdown, drawings, screenshots)
flasher/              USB flasher
PCBA/release/         adapter board release files
mech/                 enclosure (STEP files and the scripts that generate them)
```

## Tests and tools

- **Host tests** (run on a computer, no hardware needed):

  ```
  c++ -std=c++17 -Ilib/Tach/src lib/Tach/test/host_test.cpp lib/Tach/src/TdaCalc.cpp -o /tmp/tda_test && /tmp/tda_test
  c++ -std=c++17 -Ilib/Emag/src lib/Emag/test/host_test.cpp lib/Emag/src/EmagProtocol.cpp -o /tmp/emag_test && /tmp/emag_test
  ```

- **P-Mag simulator** (`tools/pmag_sim.py`): one simulated ignition on a
  serial port or a virtual port, for testing without an engine, including
  lost commands and a slow power-up. Manual:
  [`tools/pmag_sim.md`](tools/pmag_sim.md).
- **TDA bench test** (`tools/tda_bench.py`): drives a Rigol DG 900 Pro series two-channel signal
  generator as left and right tach and checks the device's readings: accuracy,
  alarm, missed pulses, jitter, dropouts, sweeps, rough idle, soak and a mag
  check. Manual: [`tools/tda_bench.md`](tools/tda_bench.md).
- **Screenshots** (`tools/screenshot.py`): saves the unit's screen as a PNG
  over USB; the pictures in the user manual are made with it. Manual, with how
  each picture is set up: [`tools/screenshot.md`](tools/screenshot.md).
- **GitHub Actions** builds the firmware and runs the host tests on every
  push. Pushing a tag `fw-YYYY-MM-DD-HHMM` publishes a release with that
  firmware.

## License

- Software: GPL-3.0-or-later
- Hardware (board and enclosure): CERN-OHL-S-2.0
- Documentation: CC BY-SA 4.0

Details in [`LICENSING.md`](LICENSING.md); third-party components in
[`THIRD_PARTY_NOTICES.md`](THIRD_PARTY_NOTICES.md).
