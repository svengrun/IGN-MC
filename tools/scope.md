# Scope control (`tools/scope.py`)

`scope.py` drives the Rigol MHO984 over the LAN for the rev B bench checks: screenshots, measurements,
waveforms, channel / trigger set-up, the built-in generator (G1 / G2) and switching levels of a threshold
circuit (`crossings`). Python standard library only; any `python3` runs it.

Scope: 192.168.20.80, raw SCPI socket 5555 (`--ip`, `--port` to change). Checked against the scope on 2026-12-14
(DG902 CH1 / CH2 on scope CH1 / CH2, G1 / G2 on CH3 / CH4, BNC cables at 1x).

**Probes: 10x by default.** `--probe R` (before the command, e.g. `scope.py --probe 1 chan 3 ...` for a BNC
cable) sets the ratio:
- `chan` and `preset` write it to the channel first, then scale and offset (volts at the probe tip; the scope
  rescales V/div when the ratio changes, so the order matters). Any ratio is taken (3.3x was).
- `meas`, `wave` and `crossings` don't change it; they warn if a channel's ratio differs from `--probe`, since
  the scope scales every reading by it (10x set on a 1x cable read 49.7 V for 4.97 V).

## Commands

| Command | Does |
|---|---|
| `idn` | Identify the scope (link check) |
| `shot FILE.png` | Screenshot |
| `meas ITEMS --ch 1,3` | Measurements, e.g. `VTOP,VBAS,VMAX,VMIN,FREQ,PDUT,RTIM,FTIM`; `--` = couldn't be made (asked twice; e.g. off screen) |
| `meas RRDelay --ch 1 --ch2 2` | Two-source items: `RRDelay FFDelay RFDelay FRDelay RRPHase ...` |
| `chan N --on --scale V --offset V --label NAME` | Channel set-up; also `--coupling`, `--bwl`, `--imp`, `--off` |
| `timebase S [--offset S]` | Horizontal scale (s/div); prints the sample rate |
| `trig --src N --level V --slope POS/NEG/RFAL --sweep AUTO/NORM/SING` | Edge trigger |
| `trig --src D0 ...` | The same on a logic channel (no `--level`: it uses the logic threshold) |
| `trig --src D0 --pulse-below 0.002 --slope POS/NEG` | Triggers on a high / low pulse shorter than this (s), e.g. a double tach edge; also on channels 1..4 with `--level` |
| `logic --thr V --on D0-D7 --off D8-D15 --label D0=TACH_L,D1=TACH_R` | Logic probe set-up; without options it prints the thresholds and the channels shown |
| `run` / `stop` / `single` | Acquisition |
| `wave N FILE.csv [--raw]` | Waveform as CSV (time s, volts): 1000 screen points, or the whole memory with `--raw` |
| `crossings --sig N --ref M` | CH N volts at every edge of CH M (interpolated), min..max per direction |
| `gen 1 --func SQU --freq 60 --high 5 --low 0 --on` | Generator; also `--duty`, `--symmetry`, `--phase`, `--sync`, `--off` |
| `logic-save FILE.csv [--ch D0-D7] [--rs232 D4-D7]` | Every change of the logic channels on the screen (time s, 0 / 1 per channel); prints the RS-232 text on the channels named (8N1, idle high, `--baud` 9600) |
| `logic-look [FILE.csv] [--ch D0,D1]` | Quick look at up to 4 logic channels (default D0-D3): a text trace, edges, share of time high, frequency; with a file also the points as CSV |
| `preset logic` | Rev B test pads on D0..D7 (below) |
| `preset power / tach / rs232` | Starting set-up for the rev B bench checks (labels, scales, trigger) |
| `setup-save FILE` / `setup-load FILE` | Whole scope set-up to / from a file (~3 KB) |
| `scpi CMD ...` | Any command; queries print their reply, others are error-checked |

Examples:

```bash
python3 tools/scope.py setup-save before.stp
python3 tools/scope.py preset tach
python3 tools/scope.py gen 2 --func RAMP --symmetry 50 --freq 2 --high 8 --low 0 --on
python3 tools/scope.py crossings --sig 1 --ref 3
python3 tools/scope.py setup-load before.stp
```

## Logic probe (PLA2216)

`preset logic` sets D0..D7 up for a rev B board: 1.65 V threshold, labels, 20 ms/div, 10 M memory, trigger on D0,
all 16 channels shown, automatic rolling off. The analog channels stay as they are. Probe ground on TP3 or M-Bus
pin 3; 3.3 V signals only, never the bus voltage or a tach line. The one exception is D2 on TP10 (below).

**Plug the probe in the right way round:** the big connector also fits reversed. The scope then still reports a
probe, but the channels flicker or stick and ignore the threshold. After turning it round, restart the scope and
calibrate the probe with all leads off (LA menu). Quick check: `logic --thr 15` = all channels low, `--thr -15` = all high.

| Channel | Test pad (rev B) | M-Bus pin (rev A and B) | Signal |
|---|---|---|---|
| D0 / D1 | TP6 / TP7 | 19 / 20 | Tach outputs left / right |
| D2 | TP10 | none | Discrete alert output at DA-15 pin 1 (carries its load's supply, e.g. 12 V) |
| D3 | TP11 | 10 (rev B only) | Strap at boot, then the discrete alert output's drive (high = on) |
| D4 / D5 | TP12 / TP13 | 15 / 16 | RS-232 left RX / TX |
| D6 / D7 | TP14 / TP15 | 22 / 21 | RS-232 right RX / TX |
| Ground | TP3 | 3 | |

The M-Bus header is the easier place to clip on: its pin ends stick out on the outer side (checked on rev A; rev B has
the same header, pins from the ordered board's test data). Odd pins are the row at the board edge. Right RX / TX are
22 / 21, the other way round than left. Keep off pin 28 (5 V) and 12 (3.3 V); clip with the unit off.

To record commands and replies on both ports for one second, starting at the next command to the left ignition:

```bash
python3 tools/scope.py trig --src D5 --slope NEG --sweep NORM
```

```bash
python3 tools/scope.py timebase 0.1 --offset 0.4
```

```bash
python3 tools/scope.py single
```

```bash
python3 tools/scope.py logic-save capture.csv --ch D4-D7 --rs232 D4-D7
```

- `meas FREQ,PWID,PDUT --ch D0,D1` measures logic channels too.
- `logic-look` is for slow signals (tach, status, strap): 2 s for one channel, 4 s for four. It reads the 1000 screen
  points, 0.2 ms apart at 20 ms/div, so edges are only that exact and shorter pulses can be missed; for RS-232 or a
  double tach edge use `logic-save` or `trig --pulse-below`. In the text trace `_` is low, `#` high, `|` both.
- How it works: math channels can use logic channels, and `:WAV:SOUR` takes math channels. MATH1.. are borrowed and put
  back after. A math trace can stay the old one for up to 0.5 s after a change, so each channel is read as "D or D" and
  as "not D" and accepted only if they are exact opposites. A running scope is stopped for the read and started again.
- `logic-save` stops the scope while it reads (6..10 s) and saves the last finished capture. After `single`, wait
  until `scpi ':TRIG:STAT?'` says STOP. Times are rounded to 0.01 of their unit (10 us beyond +-1 ms). With 10k
  memory, 20 ms/div gives only 80 us steps, too coarse for 9600 baud; `preset logic` sets 10 M.
- From 50 ms/div the scope rolls by default: no trigger, half-filled captures. `preset logic` turns that off
  (`:TIM:ROLL 0`).
- RS-232 text: `<0D>` = not printable, `<?>` = no stop bit (wrong baud rate, or the capture began inside a byte).
- **Leave the scope's own RS-232 decoder off for logic channels.** With a line at 0 V (an unpowered board), or with its
  event table on, it empties the table `logic-save` reads until the scope is restarted.
- Why a table (firmware 00.01.00.00.26, 2026-12-20): `:WAV:SOUR` takes only analog and math channels, so `logic-save`
  reads the event table of a parallel decoder on bus 4. It is empty while any of the 16 channels is hidden: the
  script shows them for the read, but a `single` taken with hidden channels can't be read. It refuses reads (-200)
  while decoding, and after a STOP sent to an already stopped scope.
- After a capture that table can stay the one of an older capture for seconds. So `logic-save` decodes D7..D0 first
  (2 hex digits), then all 16 (4 digits): the change of width shows that the table is new.
- The guide's values for `:BUS<n>:PAR:ENDian` are wrong: the firmware takes LSB (normal) or MSB.
- `:LA:ENABle 1` switches all 16 channels on, even when the logic inputs are on already; `logic` sends it only when
  they are off.
- Checked with G1 on D0 (3.3 V square, 50..200 Hz and 4800 Hz) and, on 2026-12-20, on a rev A board with both P-Mag
  simulators against their own logs, no differences: Config page (11 captures of 1 s, 104 lines) and the E-Mag page's
  stream (8 captures, 16 frames, left / right spacing within 1 ms).
- `logic-look` checked the same day with G1 on D0 (50..400 Hz, 20..70 % high) next to constant high and low channels:
  7 of 7 right, and all 29 edges of one capture within one point of `logic-save`. 0.1 ms pulses, half a point,
  all showed up as one point (one try, so don't count on it).

## Switching levels (`crossings`)

For the tach front end: a slow triangle on the tach line (scope generator, `--symmetry 50`), the
line on one channel and the Schmitt output on another. `crossings --sig <line> --ref <output>` gives the line
voltage at each output edge: rise = one threshold, fall = the other (the output inverts). The crossing level
of the reference defaults to half way between its min and max; `--level` sets it. The scope is stopped for both
downloads (one acquisition) and started again. Use a timebase that shows several triangle periods.
Checked with G1 square and G2 triangle (8 V) locked at 20 Hz: 3.96 V at every edge in phase, 2.01 / 5.95 V
with 45° between them.

## Generator safety

- Levels beyond `--max` (default ±10 V) are refused before anything is sent.
- The output is switched off while settings change and read back afterwards; the scope clamps out-of-range
  values without an error, so a clamped value is reported and the output stays off.
- Levels with impedance `FIFTy` are refused: the impedance setting only changes how levels are shown (the
  output into a high-Z input stays the same, read-back halves), so OMEG reads true on a board input.
- Limits seen: OMEG 2 mV..20 Vpp within ±10 V, FIFTy 1 mV..10 Vpp within ±5 V; square to 20 MHz, sine to
  100 MHz, amplitude halves above 50 MHz.

## Scope behaviour the script handles

- A query that fails gets no reply at all: every query has a timeout, then the error queue is shown.
- Short forms without a default node fail (`:SOUR1:VOLT?`; use `:SOUR1:VOLT:AMPL?`).
- Each `:MEAS:ITEM?` adds the item to the on-screen Result panel; `meas` clears it after (`--keep` leaves it).
- Labels are sent without quotes (the scope keeps quotes as part of the label); spaces become `_`.
- `wave --raw` stops the scope (`run` starts it again); 1 M points arrive in four 250k blocks.
- Never sent: calibration, option, flash, model change, NVCLear (see the firmware command list in the private
  bench folder).
