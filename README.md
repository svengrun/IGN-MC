# IGN-MC: Ignition Monitor & Configurator

![Boards: Core2 | CoreS3](https://img.shields.io/badge/boards-Core2%20%7C%20CoreS3-2f7fe0)
![Firmware: GPL-3.0](https://img.shields.io/badge/firmware-GPL--3.0-555)
![Hardware: CERN-OHL-S-2.0](https://img.shields.io/badge/hardware-CERN--OHL--S--2.0-555)
![Docs: CC BY-SA 4.0](https://img.shields.io/badge/docs-CC%20BY--SA%204.0-555)

A cockpit display and setup tool for one or two Emagair E-Mag / P-Mag electronic
ignitions. It is built on an M5Stack Core2 v1.3, CoreS3, CoreS3 Lite or CoreS3 SE (ESP32 /
ESP32-S3, 320x240 touch screen) and a small adapter board that connects it to the ignitions'
serial ports and tach outputs.

**Start here:** [build it](docs/assembly.md) · [quick start](docs/manual.md#2-quick-start) ·
[user manual](docs/manual.md) · **[try it in your browser](https://svengrun.github.io/IGN-MC/)** (the real firmware, no hardware needed)

<table>
<tr>
<td width="50%" valign="top"><img src="docs/img/screen_emag.png" alt="E-Mag page: advance, rpm, volts, coil bars and the TD" width="320"><br>Live data from both ignitions, with coil bars and the timing divergence alarm</td>
<td width="50%" valign="top"><img src="docs/img/screen_config.png" alt="Config page: settings of both ignitions side by side" width="320"><br>The settings of both ignitions side by side; a value that isn't as it should be shows in red</td>
</tr>
</table>

> **Not certified for use in aircraft.** IGN-MC is an experimental project.
> It is not made, endorsed or supported by Emagair (Hartzell Aviation).
> Use it at your own risk.

## What it does

<table>
<tr>
<td width="240" valign="top"><img src="docs/img/td_ok.png" alt="TD 1.5 deg, left leads (green)" width="224"><br><img src="docs/img/td_warn.png" alt="TD 5.1 deg (yellow)" width="224"><br><img src="docs/img/td_alarm.png" alt="CHECK IGNITION banner (red)" width="224"></td>
<td valign="top"><b>Timing divergence (TD)</b><br>Compares the left and right tach pulses and shows how far the two ignitions' timing differs, in crank degrees, as a number and a bar. Above 6° for 2 s it shows a red <b>CHECK IGNITION</b>. Independent of rpm and acceleration, and tolerant of missed pulses and a rough idle. During a mag check it shows which ignition is off and holds the alarm back.</td>
</tr>
<tr>
<td width="240" valign="top"><img src="docs/img/coil_r34_short.png" alt="Coil bars: right ignition cylinders 3 and 4 in the red" width="224"></td>
<td valign="top"><b>Live data and coil health</b><br>Target advance, rpm (from the tach inputs or the ignitions' own data) and each ignition's supply voltage, plus four coil bars (left and right, cylinders 1/2 and 3/4) for trend monitoring: an open or shorted coil wire shows as a bar in the red.</td>
</tr>
<tr>
<td width="240" valign="top"><img src="docs/img/screen_config_banner.png" alt="Config page: Left not on BASE banner" width="224"></td>
<td valign="top"><b>Configuration you can trust</b><br>Reads ADV shift, max ADV, max rpm, start delay, tach pulses per revolution, prop angle and firmware revision from both ignitions. The unit keeps the one set of settings both ignitions should have (<b>BASE</b>), warns when one has others, also with the engine running, and puts it right with two taps. Settings are changed on the web page and written only with the engine stopped, while the Config page is open on the unit; every value is read back before it is stored.</td>
</tr>
<tr>
<td width="240" valign="top"><img src="docs/img/screen_timing.png" alt="Timing page: BASE and two presets" width="224"></td>
<td valign="top"><b>Timing presets</b> (optional)<br>Up to two named sets of max ADV and ADV shift besides BASE, switched on the unit with two taps, also with the engine running. They are only in the ignitions' memory, never stored: after a power-off the ignitions are back on their stored settings.</td>
</tr>
<tr>
<td width="240" valign="top"><img src="docs/img/web_not_base.png" alt="Web page: settings table" width="224"></td>
<td valign="top"><b>Wi-Fi web page</b><br>Its own access point <code>IGN-MC-XXXX</code> or your network, at <code>http://ign-mc.local</code>: live state, the settings of both ignitions next to BASE, with write and read-back, a filterable log viewer, log file downloads from the SD card, timing presets, display options and firmware upload (installed only after a tap on the unit). No internet needed.</td>
</tr>
<tr>
<td width="240" valign="top"><img src="docs/img/screen_brightness_auto.png" alt="CoreS3 brightness page, Auto" width="224"></td>
<td valign="top"><b>CoreS3 extras</b><br>Automatic screen brightness from its light sensor, held while a hand is near, dimming smoothly down to a dark cockpit. Vibration logging (total, 1x and 2x crank order) from its accelerometer.</td>
</tr>
</table>

And also:

- **Engine lock**: above 50 rpm (tach or ignition data) the Config, Setup and Wi-Fi pages are blocked,
  and no settings can be stored and no firmware installed. Without tach wires, an engine start is only
  noticed on the pages with live data.
- **One ignition is enough**: with a magneto on the other side, set "Left only" or "Right only" on the web page.
- **Logging**: every byte to and from both ignitions, one tach/TD line a second, aircraft bus and unit
  power, settings checks and timing switches, and on the CoreS3 vibration and screen brightness; to the SD
  card, USB and the web page. SD and USB logging are off until switched on once on the Setup page.
- **More with adapter board rev B** ([rev A or rev B?](#rev-a-or-rev-b)):
  - **Dual power**: a second input for a backup battery or avionics bus. If one supply drops, the other
    takes over without a restart.
  - **Discrete alert output**: switches a panel light or an EFIS input when the timing divergence alarm
    comes on. If you like, also when an ignition isn't on BASE.
  - **Lighting bus input**: the screen follows your panel dimmer, with a brightness curve you calibrate on
    the web page.
  - **Lighter tach inputs**: they need about a twelfth of the current, so sharing a tach wire with an EFIS
    is easier.
  - **Clean restart after low voltage**: the unit comes back by itself after a deep supply dip.
- **Firmware update** from the SD card, from the web page, or over USB with the
  flasher script. A new firmware that doesn't start falls back to the previous one.
- **RPM source**: the tach pulses, the ignitions' data below a set rpm (*Hybrid*, for tachs that
  drop pulses at idle), or the ignitions' data only (no tach wires, no TD).
- **Power**: runs on the aircraft bus (or USB on the bench).

## Hardware

| Part | |
|---|---|
| M5Stack Core2 v1.3, CoreS3, CoreS3 Lite or CoreS3 SE | All four run IGN-MC. They differ in touch buttons, automatic brightness and vibration logging: see the [comparison table](docs/manual.md#31-the-unit-and-its-adapter-board) in the manual. The older Core2 (v1.0) and Core2 v1.1 are not supported. |
| Core2 / CoreS3 adapter board | Plugs into the M-Bus of either board. Two RS-232 transceivers, two tach inputs, a 5 V buck converter from the aircraft bus, bus-voltage sense. One DA-15 connector to the aircraft. Two revisions: [rev A or rev B?](#rev-a-or-rev-b) |
| Enclosure | 3D-printable panel adapter that holds the Core2 (or CoreS3) and the adapter board |

<p align="center"><img src="docs/img/wiring.svg" alt="Wiring overview: IGN-MC between the two P-Mags and the aircraft bus" width="640"></p>

### Rev A or rev B?

**Building a new one? We recommend rev B.** It does everything rev A does and adds the features listed above.

**Rev A is a good board.** New firmware is made for both boards, and it finds out by itself which one it's on.
If you have a rev A, there's no need to replace it unless you want what rev B adds.

| | Rev A | Rev B |
|---|---|---|
| Ignition data, settings, TD alarm, logging, web page | yes | yes |
| Dual power, discrete alert output, lighting bus input | no | yes |
| Supply dips | keeps running down to about 4.8 V; after a deeper dip it may need switching on by hand | restarts by itself below about 6.5 V; keeps running if a backup is connected |
| Machine-placed parts | 51 | 77 |
| Board, 50 x 50 mm, 2 layers | more room between parts | tighter layout, one very fine-pitch chip |
| Cost to have it made | lower | higher |
| Soldered by hand | 2 connectors | 2 connectors |

Both fit the same enclosure, and a rev A harness fits rev B unchanged. The
[test report](adapter-board-revB/docs/IGN-MC-adapter-revA-revB-report.pdf) compares them on the bench.

### Files

Everything needed to order and build the board (Gerbers, BOM, pick-and-place,
schematic, EasyEDA source, ordering settings, DA-15 pinout, power limits) is in
[`adapter-board/`](adapter-board/) (rev A) and
[`adapter-board-revB/`](adapter-board-revB/) (rev B).
The enclosure is in [`mech/`](mech/).

## Building it

The assembly and installation guide, [`docs/assembly.md`](docs/assembly.md),
takes you through it step by step, with a drawing for each step, for both boards.
It shows how to tell the two sides of the board apart, which matters before you solder the
connectors. Each release also has it as a PDF.

**What you need:**
- the adapter board, ordered with its SMT parts fitted (J1 and J2 are
  soldered by hand); [how to order rev B, step by step](adapter-board-revB/README.md#ordering-jlcpcb);
- the printed frame (`mech/`);
- an M5Stack Core2 v1.3, CoreS3, CoreS3 Lite or CoreS3 SE;
- the DA-15 connector, the pin header, inserts, screws and rods;
- a soldering iron with a heat-set insert tip, a multimeter, and a male DA-15 plug (the
  harness plug will do) to line up the pins while soldering.

The full parts and tools list is in section 1 of the guide.

## Getting the firmware

Each board has its own firmware file; a file for the other board is refused.

| Board | Firmware file | Flasher zip |
|---|---|---|
| Core2 v1.3 | `ign-mc-<version>.m5fw` | `IGN-MC-flasher-<version>.zip` |
| CoreS3, CoreS3 Lite, CoreS3 SE | `ign-mc-cores3-<version>.m5fw` | `IGN-MC-flasher-cores3-<version>.zip` |

- **Ready-made**: download it from the [Releases](../../releases) page.
- **Build it yourself**: install [PlatformIO](https://platformio.org/), then
  in this folder run the line for your board:

  ```
  pio run -e m5stack-core2
  pio run -e m5stack-cores3
  ```

  The file lands in `firmware/`. The version is the build time (`YYYY-MM-DD-HHMM`);
  the unit shows it on the Setup page.

The firmware finds out by itself whether the adapter board is rev A or rev B. The web page's
header names the board; a firmware that doesn't name it is too old for the rev B functions.

## Installing it

**The first time, over USB.** Download the flasher zip for your board from the release, unzip it
and run this in its folder (Windows: `py flash_m5.py`):

```
python3 flash_m5.py
```

It flashes the firmware in the zip to the attached unit and checks the version it runs
afterwards (with several units attached, it asks which). It sets up its own Python dependencies on the first run. For a file you built
yourself:

```
python3 flasher/flash_m5.py firmware/<file>.m5fw
```

More in [`flasher/README.md`](flasher/README.md).

**Updates**, with the engine stopped:

- **Web page**: Firmware section, choose the file, Install, then tap Install on the unit.
- **SD card**: copy the `.m5fw` to the card's root folder, then on the unit
  open Setup, pick the file and tap Install.

Keep the power on for 15 seconds after the restart: until then the unit goes back to the
previous firmware if it is switched off.

## Using it

The user manual is [`docs/manual.md`](docs/manual.md); each release also has it as a PDF.
Start with its [quick start](docs/manual.md#2-quick-start): wiring, timing the P-Mags to TDC,
storing BASE and the first engine run.

Swipe left and right to change pages, or on the Core2 and the CoreS3 SE use the three touch
buttons below the screen: left = Brightness, middle = live data, right = Config. Setup and
Wi-Fi are reached by swiping.

| Page | |
|---|---|
| Brightness | Screen brightness (CoreS3: the screen's light, with Auto from its light sensor) |
| E-Mag | Live data and the TD |
| Timing | Switch between BASE and the timing presets; only there once presets are set up and allowed |
| Config | Settings of both ignitions, side by side; store or write BASE. Engine stopped only |
| Setup | Firmware update from SD, log switches, touch sound. Engine stopped only |
| Wi-Fi | Off / access point / client, QR code to join or open the page. Engine stopped only |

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
  Adapter/            adapter board rev A / B detection, discrete alert output
  Rs232/  Power/  Brightness/  Vibration/  Settings/
tools/                build script, P-Mag simulator, TD bench test, rev B board test,
                      bench instruments, screenshots over USB, manual PDF build,
                      assembly drawings
simulator/            the whole unit without hardware (screen, web page, engine, ignitions):
                      as a program on your Mac, started from the terminal,
                      or as one web page for any browser
docs/                 user manual and assembly guide (Markdown, drawings, screenshots);
                      how to edit them: docs/README.md
flasher/              USB flasher
log-analyzer/         log files -> charts (HTML), CSV and a summary on a computer
adapter-board/        adapter board release files, rev A
adapter-board-revB/   adapter board release files, rev B
mech/                 enclosure (STL to print, STEP files and their scripts)
```

## Tests and tools

- **Host tests** (run on a computer, no hardware needed), for example these two; all of them
  are in [`.github/workflows/build.yml`](.github/workflows/build.yml):

  ```
  c++ -std=c++17 -Ilib/Tach/src lib/Tach/test/host_test.cpp lib/Tach/src/TdCalc.cpp -o /tmp/td_test && /tmp/td_test
  c++ -std=c++17 -Ilib/Emag/src lib/Emag/test/host_test.cpp lib/Emag/src/EmagProtocol.cpp -o /tmp/emag_test && /tmp/emag_test
  ```

- **IGN-MC simulator** (`simulator/`): the real firmware on a Mac, with its screen, its web page
  and a simulated engine and ignitions in one browser window; also builds as a single web page
  for any computer, and runs automatic tests of the whole unit. No hardware needed. Guide: [`simulator/README.md`](simulator/README.md).
- **P-Mag simulator** (`tools/pmag_sim.py`): one simulated ignition on a
  serial port or a virtual port, for testing without an engine, including
  lost commands and a slow power-up. Manual:
  [`tools/pmag_sim.md`](tools/pmag_sim.md).
- **TD bench test** (`tools/td_bench.py`): drives a Rigol DG 900 Pro series two-channel signal
  generator as left and right tach and checks the device's readings: accuracy,
  alarm, missed pulses, jitter, dropouts, sweeps, rough idle, soak and a mag
  check. Manual: [`tools/td_bench.md`](tools/td_bench.md).
- **Rev B board test** (`tools/revb_board.py`): checks an assembled rev B
  adapter board through its DA-15 in about 1.5 minutes with bench instruments. Wiring, limits and what to do after
  a FAIL: [`tools/revb_board.md`](tools/revb_board.md).
- **Log analyzer** (`log-analyzer/`): turns SD card or web log files into an
  interactive chart page, a CSV of all decoded values and a summary (mag checks,
  TD alarms, tach check, volts). Python standard library only; each release has
  it as `IGN-MC-log-analyzer-<version>.zip` with Mac and Windows launchers.
  Manual: section 9.2 of the user manual and
  [`log-analyzer/README.md`](log-analyzer/README.md).
- **Screenshots** (`tools/screenshot.py`): saves the unit's screen as a PNG
  over USB; most screen pictures in the user manual are made with it. Manual, with how
  each picture is set up: [`tools/screenshot.md`](tools/screenshot.md).
- **GitHub Actions** builds the firmware and the browser simulator and runs the
  tests on pushes that change them. Pushing a tag `fw-YYYY-MM-DD-HHMM` publishes a release with that
  firmware, the flasher, log analyzer and simulator zips and the manual PDFs, and puts the simulator on
  its [website](https://svengrun.github.io/IGN-MC/).

## License

- Software: GPL-3.0-or-later
- Hardware (board and enclosure): CERN-OHL-S-2.0
- Documentation: CC BY-SA 4.0

Details in [`LICENSING.md`](LICENSING.md); third-party components in
[`THIRD_PARTY_NOTICES.md`](THIRD_PARTY_NOTICES.md).
