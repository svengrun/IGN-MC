# IGN-MC simulator (Mac and browser)

The whole unit on a Mac, without hardware. The simulator is always a CoreS3: its touch screen, its web page, and an engine with two
ignitions around it. It runs the real firmware (`src/` and `lib/`, unchanged), so what you see is
what the unit does. **Nothing is connected to a real ignition.**

## Start

Double-click `IGN-MC Simulator.command`, or:

```
python3 simulator/simulator.py
```

It builds what changed (a few seconds), then opens <http://127.0.0.1:8080/>. Ctrl-C ends it.
`--reset` starts as new, `--port N` uses another port.

Needed: Apple's command line tools (`xcode-select --install`), and the firmware built once with
PlatformIO (`pio run`), which fetches the M5GFX display library.

After a change in the firmware, end the simulator and start it again. The firmware version on the
screen is the one of the last PlatformIO build, not of the change.

## Use

- **The unit** (left): click = tap, drag sideways = swipe. Switch it off and on or restart it at the
  top right.
- **Try a situation**: mag check, timing alarm, lost tach wire, dead serial line, changed settings,
  ignitions that wake up late.
- **Engine, ignitions, aircraft** (middle): everything one by one. The ignitions show what they run
  on, with "(stored ...)" where their permanent memory differs. "Set from outside" changes a setting
  as another display would.
- **The unit's web page** (right): the real one. Settings, presets, log files and firmware updates
  work, including the taps the unit asks for. It is there while the unit's Wi-Fi is on.

Settings, SD card and ignitions are kept in `simulator/data/`; the SD card is the folder
`simulator/data/sd/`. It has four sample firmware files to try an update with: an older and a newer
one, and two for another board, which the unit has to refuse. They hold no program: after
an "install" the simulator goes on with its own build.

## In the browser

**Just want to try it?** Open **https://svengrun.github.io/IGN-MC/**. Nothing to install. It always runs the
firmware of the newest release.

To keep a copy that works without internet, download `IGN-MC-simulator-<version>.zip` from a release, unzip it
and double-click `ign-mc-simulator.html`.

The same simulator as one HTML file that needs no Mac, no installation and no server program: on
Windows, a tablet or a phone, from any web space or opened as a file.

```
python3 simulator/build.py --web
```

makes `simulator/build-web/ign-mc-simulator.html` (about 1 MB); `--zip` instead of `--web` also packs it
with a README and the license texts, ready to pass on. GitHub does that at every build, tests it, and
attaches the zip to each release. After a release in the public repository it also puts the page on the
website above (job `website` in `.github/workflows/build.yml`). The firmware is compiled to
WebAssembly and runs in the visitor's browser; nothing is sent anywhere. Settings, SD card and
ignitions are kept in that browser, **Start as new** clears them. Open in several tabs, only the
first one saves. The file contains the compiled firmware: publish it only if that firmware may be
public, and with its source (GPL) and the notices of the parts that come from others
([`THIRD_PARTY_NOTICES.md`](../THIRD_PARTY_NOTICES.md), "In the simulator").

Needed once: Emscripten, in the PATH or in `~/emsdk`:

```
git clone https://github.com/emscripten-core/emsdk ~/emsdk
export EMSDK_PYTHON=~/.platformio/penv/bin/python
~/emsdk/emsdk install 7.0.5
~/emsdk/emsdk activate 7.0.5
```

(PlatformIO's Python, because the one of macOS is too old for it.)

## What it can't show

- Hardware: real RS-232 levels, tach edges, Wi-Fi, the power chip, SD card faults, colours and
  brightness of the real screen, speed and memory limits of the ESP32.
- Real ignitions. The commands and replies follow what is known of a P-Mag; advance curve, coil
  values, voltages and rpm drop are made up.

## Tests

```
python3 simulator/test/sim_test.py
python3 simulator/test/sim_test.py --sanitize
python3 simulator/test/sim_test.py --web
```

Six groups at the same time, about a minute: settings and BASE, settings compared with the engine running, a timing switch cut off by a restart, a flight with alarm, mag check and
presets, SD card and firmware updates with rollback, and all pages with power, Wi-Fi and factory
reset. `--sanitize` also looks for memory errors and undefined behaviour in the firmware. `--web` tests
the browser version's firmware in Node; the page around it needs a look in a browser.

## How it is made

`shim/` stands in for Arduino, ESP-IDF, M5Unified and SdFat, `src/Hw.cpp` for the hardware,
`src/World.cpp` for engine and ignitions, `src/WebServer.cpp` for the network, and `src/main.cpp`
serves `window.html`. In the browser version `web/worker.js` and `web/page.js` take the place of the
network connections and the files. New hardware calls in the firmware need their counterpart there: the build
says which. Only programs on this Mac can reach the simulator.
