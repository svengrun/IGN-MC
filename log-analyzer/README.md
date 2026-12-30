# IGN-MC log analyzer

The log analyzer turns IGN-MC log files into charts, spreadsheets and a short summary on a
computer. It reads:

- `LOGnnnn.TXT` files copied from the unit's SD card, and
- the zip the web page's **Log files** card downloads ("Download new" / "Download all").

For each log it writes:

| File | What it is |
|---|---|
| `LOGnnnn.html` | Chart page. Opens in any browser, works offline, and sends nothing anywhere. |
| `LOGnnnn.csv` | Every value with its time stamp, for Excel, Numbers, Google Sheets or LibreOffice. |
| `LOGnnnn_settings.csv` | The ignition settings read during that power-on. Only written if the log has any. |

It also prints a summary in the window, which is repeated on the chart page.

You need **Python 3.8 or newer**. Nothing else has to be
installed.

## 1. Getting it

Every release on GitHub has a file named `IGN-MC-log-analyzer-<version>.zip`. Unzip it anywhere. The
folder `IGN-MC-log-analyzer` contains:

| File | Purpose |
|---|---|
| `log_analyzer.py` | The analyzer. A single file with the chart page built in. |
| `Analyze logs (Mac).command` | Double-click launcher for macOS. |
| `Analyze logs (Windows).bat` | Double-click launcher for Windows. |
| `README.md` | This guide (plain text, readable in any text editor). |

## 2. Quick start

1. Put your log files, or the downloaded log zip, in the `IGN-MC-log-analyzer` folder.
2. Double-click the launcher for your computer.
   - **Mac:** the first time, macOS may refuse to open it. Right-click it, choose **Open**, then
     **Open** again.
   - **Windows:** it uses `py -3`, or `python` if `py` is not installed.
3. The chart pages open in your browser, and the summary is shown in the window.

Where the output files go:

- For a `.TXT` log, the files are written next to it.
- For a zip, they go in a folder with the zip's name, next to the zip.

If the folder has no logs or log zips, a file picker opens so you can choose some.

## 3. Command line

Run it from a terminal in the analyzer folder. On Windows, type `py` instead of `python3`.

```bash
python3 log_analyzer.py
```

```bash
python3 log_analyzer.py LOG0003.TXT --from 200 --to 400
```

```
python3 log_analyzer.py [options] [inputs ...]
```

### Inputs

| Input | What is read |
|---|---|
| *(none)* | Every `LOGnnnn.TXT` and every log zip in the current folder and in the analyzer's own folder. A zip counts if its name contains "log" but not "analyzer". If nothing is found, a file picker opens. |
| `LOG0003.TXT` | That log file. |
| `IGN-MC-logs-2026-12-01.zip` | Every `LOGnnnn.TXT` inside the zip. |
| a folder | Every `LOGnnnn.TXT` and zip in that folder. Subfolders are not searched. |

You can give several inputs at once.

### Options

| Option | Default | What it does |
|---|---|---|
| `--from T` | start of the log | Only use log lines from `T` seconds since power-on. The summary covers this window only. |
| `--to T` | end of the log | Only use log lines up to `T` seconds since power-on. |
| `--out FOLDER` | next to the log | Write all output files to this folder. It is created if needed. |
| `--sparse` | off | Each CSV row holds only the values of its own log line. See [CSV rows](#51-rows-and-carried-values). |
| `--no-html` | off | Skip the chart page. Only the CSV files and the summary are made. |
| `--open` | off | Open the chart pages in the browser. Without inputs they open anyway. If there are more than 5 pages, only the last 5 open. |
| `--list` | | Print what every CSV column means, then stop. |
| `--version` | | Print the analyzer's version, then stop. |
| `-h`, `--help` | | Print the options, then stop. |

The analyzer exits with code 0 if it analyzed at least one log, and 1 otherwise. A file that is not
an IGN-MC log is skipped with a message.

## 4. The chart page

The **left side** holds the controls:

- **Views** are ready-made sets of charts:

  | View | Values |
  |---|---|
  | Mag check | tach rpm both sides, TD, target advance both sides |
  | Timing | TD, tach rpm both sides |
  | Ignition supply | ignition volts both sides, aircraft bus, tach rpm |
  | Coils | all four coil bars, tach rpm |
  | Tach check | tach rpm and the ignitions' own rpm, both sides, tach glitches |
  | Aircraft power | bus voltage (with lowest / highest), unit 5 V input, power chip temperature, lighting bus (adapter rev B) |
  | Screen | screen brightness (with lowest / highest), light, unusable light readings, proximity sensor, held by a hand (CoreS3 only, not the SE) |
  | Vibration | total RMS, 1x and 2x crank, vibration rpm (CoreS3 only, not the SE) |

- **Values:** tick any value to add it, and untick it to remove it. Values with the same unit share
  one chart, and each chart has only one scale. Left ignition values are blue and right ones are
  orange; dashed and dotted lines tell the other series apart. The page remembers your choice for
  the next page you open in the same browser.
- **Marks** can each be switched on or off:
  - **Ignition off (mag check):** shaded bands while an ignition reports itself switched off.
  - **TD alarm:** red lines where the TD alarm was on.
  - **Events:** dotted lines at firmware messages, settings writes and other events.

**Above the charts:**

- **Drag** across a chart to zoom in on that time range. All charts follow.
- **Zoom out** shows twice the current range.
- **Whole log**, or a double-click on a chart, shows everything.
- **Save picture** saves the charts that are shown as a PNG.

**Hover** over a chart, or tap it on a phone, to see the exact values at that time.

**Below the charts** are the **Summary** and the list of **Events**, each with its time.

The page follows the computer's light or dark mode.

## 5. The CSV file (`LOGnnnn.csv`)

`python3 log_analyzer.py --list` prints the same column list.

### 5.1 Rows and carried values

- There is one row per log line, at its own time stamp, in seconds since the unit was switched on.
  The unit has no clock, so there is no date or time of day.
- `source` says which kind of line the row comes from:

  | Source | Line | How often |
  |---|---|---|
  | `L`, `R` | left / right ignition data | about once a second per side |
  | `TD` | tach and timing divergence | once a second while a tach turns |
  | `PW` | unit power | every 10 s |
  | `VB` | vibration (CoreS3) | once a second while a tach turns, every 10 s when stopped |
  | `BL` | screen brightness and light | every 10 s (CoreS3) |
  | `event` | firmware, settings writes, other messages | when they happen |

- By default each row also shows the **latest value of every other column**, until that value is
  older than 3 s (power and vibration: 15 s). This lets you chart any column against `time_s`
  without gaps. After that, the cell is blank, so stale values are never shown as current. With
  `--sparse`, a row holds only its own line's values.

### 5.2 Columns

Columns starting `L_` are the left ignition and `R_` the right. Each side has the same columns.

**Ignition data** (from the serial stream, decoded the same way as the firmware):

| Column | Unit | Meaning |
|---|---|---|
| `L_rpm_stream` / `R_` | rpm | rpm reported by the ignition itself |
| `L_adv_deg` / `R_` | deg | target advance (P-Mag steps x 1.4) |
| `L_off` / `R_` | 0/1 | 1 while the ignition reports itself switched off (P-lead grounded, for example in a mag check) |
| `L_volts_V` / `R_` | V | the voltage the ignition runs on: its own generator, or the bus while the bus is higher |
| `L_temp_C` / `R_` | C | the temperature the P-Mag reports. **Not calibrated:** shown as sent, with unknown accuracy. Use it for trends only. |
| `L_coil12` / `R_` | 0-100 | coil bar for cylinders 1/2, as on the screen (green there = 35..75) |
| `L_coil34` / `R_` | 0-100 | coil bar for cylinders 3/4 |
| `L_byte3` / `R_` | raw | stream byte 3. Its meaning is not known (it looks like load / MAP). |

**Tach and timing divergence** (`TD` lines):

| Column | Unit | Meaning |
|---|---|---|
| `L_rpm_tach`, `R_rpm_tach` | rpm | rpm measured by IGN-MC from the tach pulses |
| `td_deg` | deg | timing divergence; + = left fires first. Blank while not armed (below 450 rpm, settling, a tach missing). |
| `td_state` | | `Ok`, `Alarm`, `Settling`, `Low`, `NoSignal`, `LeftLost`, `RightLost`, `RpmDiffer`, `PprMismatch` |
| `td_off` | | side(s) shown as OFF on the screen: `L`, `R` or `LR` |
| `glitches_L`, `glitches_R` | count | tach edges dropped as noise (less than 2 ms after the previous one) since power-on |

**Unit power** (`PW` lines, every 10 s):

| Column | Unit | Meaning |
|---|---|---|
| `supply_5V` | V | the unit's 5 V input from the adapter board, 10 s average |
| `supply_5V_min`, `supply_5V_max` | V | lowest and highest 5 V in those 10 s |
| `supply_A` | A | current drawn from the 5 V input (Core2 v1.0 only) |
| `usb_V` | V | USB-C voltage (Core2 v1.0 only) |
| `chip_C` | C | temperature of the unit's power chip (not the P-Mag) |
| `bus_V` | V | aircraft bus voltage |
| `bus_V_min`, `bus_V_max` | V | lowest and highest bus voltage in those 10 s (firmware from 2026-11-27 on) |
| `dim_V` | V | lighting bus (panel dimmer) voltage, adapter rev B only |
| `loop_ms`, `loop_max_ms` | ms | the unit's main loop: average and longest pass in those 10 s (firmware from 2026-12-19 on). Normal: about 2..3 and 40..70 ms, more in the first 10 s after the start. Over 500 ms the TD starts over |

**Vibration** (`VB` lines, CoreS3 only, not the SE):

| Column | Unit | Meaning |
|---|---|---|
| `vib_rpm` | rpm | rpm during the 1 s vibration window |
| `vib_rms_g` | g | total vibration, RMS over 1 s |
| `vib_1x_g` | g | vibration at crank speed |
| `vib_2x_g` | g | vibration at twice crank speed |
| `vib_lost` | count | vibration windows lost since the last line |

**Screen brightness and light** (`BL` lines, every 10 s, CoreS3 only, not the SE; firmware after fw-2026-12-19-1049):

| Column | Unit | Meaning |
|---|---|---|
| `screen_auto` | 0/1 | 1 = Auto, 0 = Manual or lighting bus |
| `screen_lbus` | 0/1 | 1 = the lighting bus (panel dimmer) sets the brightness, adapter rev B only |
| `screen_pct` | % | screen brightness |
| `screen_pct_min`, `screen_pct_max` | % | lowest and highest in those 10 s |
| `screen_offset` | points | Auto or lighting bus offset, blank on Manual |
| `light_lux` | lux | latest reading of the light sensor, blank if none was usable |
| `light_lux_min`, `light_lux_max` | lux | lowest and highest reading in those 10 s |
| `light_ch0`, `light_ch1` | count | the sensor's raw counts: visible + infrared, and infrared |
| `light_gain` | x | the sensor's gain for that reading (1 in bright light, 96 in the dark) |
| `light_invalid` | count | readings in those 10 s that were not valid: marked so by the sensor, or the sensor was overloaded |
| `prox` | count | latest reading of the proximity sensor, more = closer; blank on Manual or with **Hold while hand is near** off |
| `prox_min`, `prox_max` | count | lowest and highest in those 10 s |
| `prox_overload` | count | proximity readings in those 10 s that were overloaded by strong light |
| `prox_bad` | count | garbled proximity readings in those 10 s, left out by the unit |
| `hand_hold` | 0/1 | 1 = brightness held because a hand was near |

**Other:**

| Column | Meaning |
|---|---|
| `time_s` | seconds since the unit was switched on |
| `source` | see [5.1](#51-rows-and-carried-values) |
| `event` | the message text on `event` rows |

## 6. The settings file (`LOGnnnn_settings.csv`)

There is one row for each settings reply in the log. Settings are read while the Config page is
shown, and again after a write. The columns are:

| Column | Meaning |
|---|---|
| `time_s` | time of the reply |
| `side` | `left` or `right` |
| `setting` | name, from the table below |
| `value` | decoded value |
| `unit` | unit of the value |
| `detail` | raw steps or index, where useful |
| `reply` | the ignition's reply as logged, e.g. `cFC` |

The settings and how they are decoded:

| Setting | Reply | Value |
|---|---|---|
| ADV shift | `c` | degrees, steps x 1.4 (negative steps are stored as one's complement: `FC` = -3 steps = -4.2 deg) |
| Max ADV | `n` | degrees, steps x 1.4 |
| Max RPM | `m` | rpm, index x 256 |
| Start delay | `d` | as stored (0..8) |
| Tach ppr | `t` | tach pulses per revolution (1 or 2) |
| LED mode | `l` | Kill, Mode, Diag or Sens |
| P-Mag firmware | `u` | firmware revision |
| Ignition volts | `w` | V, same scale as the stream volts |
| Prop angle | `p` | degrees, first byte x 1.406 |
| Temperature | `e` | C, **not calibrated** |
| Max temperature ever | `z` | C, **not calibrated** |

## 7. The summary

The summary is printed in the window and shown on the chart page. It covers the whole log, or the
`--from` / `--to` window:

- **Header:** log name, how many seconds of data, firmware and board.
- **Ignition data:** when each side's data starts, the number of frames, and gaps over 3 s (or "no data").
- **Tach rpm:** highest rpm on each side.
- **Mag checks:** each time an ignition was off with the engine turning, with the rpm drop
  (typical rpm before and during, from the ignitions' own data if there is any) and the TD
  before and at its furthest while that side was off. "rpm not steady before" = don't trust the drop;
  "too short" = off for about a second only, so the rpm hadn't settled.
- **TD states:** how long each state lasted, the TD range outside mag checks, and each alarm with
  its peak.
- **Tach check:** whether the tach rpm matches the ignitions' own rpm in each 200 rpm band. Bands
  where the tach often reads below 90 % point to missed pulses, above 110 % to a wrong pulses per
  revolution setting or extra pulses.
- **Ignition volts by rpm**, in 400 rpm bands.
- **Aircraft bus** range (marked LOW below 11 V) and the **unit 5 V input** lowest value.
- **Unit main loop**: average and longest pass, and when it was (marked STALL over 500 ms: the TD
  starts over then). Only in logs from firmware 2026-12-19 on.
- **Vibration RMS by rpm**, in 400 rpm bands, with lost windows (CoreS3).
- **Screen brightness** and light range, and how many light readings were unusable, with when, and
  when the hand detection was overloaded (CoreS3, firmware after fw-2026-12-19-1049).
- **Damaged lines:** counts of damaged serial lines and of lines that are not IGN-MC log lines.

## 8. Notes and limits

- Values are decoded the same way as in the firmware. Older log formats are read too, for example
  `TDA` lines from before 2026-12-01 and `PW` lines without the bus range or the loop time.
- Serial lines that the unit split or that an echo cut short are joined or trimmed where that is
  safe. The rest are counted as damaged and skipped.
- The P-Mag temperature is **not calibrated**, and the meaning of stream byte 3 is not known.
  Use both only to see trends.
- Long logs work: a 96-minute log takes about 1.5 s and gives a chart page of about 2.3 MB.

## 9. License

Free software: GPL-3.0-or-later, text in `LICENSE` in the zip. The source of each release is at
<https://github.com/svengrun/IGN-MC>, under the tag `fw-<version>`.
