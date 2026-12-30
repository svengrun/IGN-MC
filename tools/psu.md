# Bench supplies (`tools/psu.py`)

`psu.py` drives the bench supplies for the rev B adapter tests: the Rigol **DP932A** over the LAN (default)
and the **DP711** over RS-232 (`--psu dp711`). Python standard library; the DP711 also needs pyserial (the
PlatformIO Python has it).

| Supply | Channel | Feeds |
|---|---|---|
| DP932A | CH1 | primary power, DA-15 pin 5 |
| DP932A | CH2 | backup power, DA-15 pin 11 |
| DP932A | CH3 (0..6 V) | spare, e.g. U6 back-on point with R17 lifted |
| DP711 | OUT | lighting bus (dimmer), DA-15 pin 2 |

All negatives go to DA-15 pin 13.

**Status (2026-12-17):** written from the DP900 Programming Guide and the DP711 commands used in the 2026-11-27
brownout runs; checked against a fake DP932A, then validated against the real **DP932A at 192.168.20.35:5555**
(SCPI raw socket) and its firmware v00.01.02 binary. Three wrong headers were
found and fixed: `:TIME:CHANnel` (was `:TIME:CHAN`), `:OUTP:OCP:DELay` (was `:OUTP:OCP:DEL`) and `:ANAL:SAVE:ROUTe`
(was `:ANAL:SAVE:ROUT`); this parser rejects the usual short forms. Everything psu.py sends is confirmed, the
`:ANAL:SAVE:ROUTe` path too: unquoted, drive letter + forward slashes (`D:/NAME.ROF` = first USB stick, `C:/` =
internal memory); setting it creates the file at once. The USB stick must be FAT32 (MBR, one partition): the
firmware has no exFAT driver (NTFS via ntfs-3g should work). Files on the supply: `:MEM:DISK?`, `:MEM:CDIR D:/`,
`:MEM:CAT?`, `:MEM:DEL NAME` (a name in the current directory; a full path is -200).
Fixed addresses since 2026-12-18: this supply 192.168.20.35, the generator 192.168.20.37 (td_bench.py's default), the
scope 192.168.20.80.

**DP711:** RS-232 at 9600 baud, by default `/dev/cu.usbserial-BG04SAQU` (since 2026-12-21; another port with
`--serial`). `psu.py` checks that a DP711 answers before it sends anything else. Setting and switching were used in the
rev B board test on 2026-12-24 (firmware 00.01.05). It reports errors for values it has taken, so go by the read-back.

**DP932A timer (`arb`), checked with a scope 2026-12-17:** the timer loads its program on its first start after
power-up or `*RST` and plays that copy on every later start; uploads after it are stored (and read back) but not
played. So `arb` sends `*RST` before each upload. That switches **every** output off and resets every channel's
limits and protection; `arb` refuses while any output is on and sets limits and protection again on its own
channel only. `--start` switches the output off, starts the timer, then switches the output on (`:TIME ON` with
the output on switches it off), so a run always begins from 0 V. The `:MEAS:VOLT:DATA?` / `:MEAS:CURR:DATA?`
blocks are 512 samples at ~1.8 kS/s (~0.29 s, recorded after the request).

## Commands

Options go before the command: `python3 tools/psu.py --ip 192.168.20.x set CH1 12.5`.

| Command | Does |
|---|---|
| `idn` | Identify the supply (link check) |
| `status [CH]` | Set and measured values, output, CV / CC, OVP / OCP and whether they tripped |
| `set CH V` | Voltage, current limit (`--amps`, default 1.0 A) and protection; output unchanged |
| `on CH` / `off CH` | Output on / off; `CH1,CH2` or `ALL` |
| `meas [CH] [--every S --for S --csv F]` | Read V / A / W once, or log them |
| `ramp CH FROM TO --step V --dwell S [--back] [--csv F]` | Step the voltage, logging each step |
| `dip CH --base V --low V --hold S [--repeat N --gap S --every S --csv F]` | Base, dip, back; logged every `--every` |
| `pull CH --hold S` | Output off for `--hold` s, then on again (input pulled: hand-over, restart) |
| `arb CH FILE.csv [--cycles N] [--end OFF/LAST] [--start [--log S]]` | DP932A built-in timer: rows `volts,amps,seconds`; resets the supply first (all outputs off) |
| `analyzer [CH] --up A [--low A] [--secs S --shot F.bmp] [--rof PATH]` | DP932A pulse current analysis (CH1 / CH2) |
| `analyzer --common CH1_C,CH2_C,CH1_P` | DP932A common analysis (live / trend plot of up to 3 items) |
| `analyzer --stop [--shot F.bmp]` | Stop a running analysis, saving the screen first |
| `shot FILE.bmp` | DP932A screen as BMP |
| `scpi CMD ...` | Any command; queries print their reply, others are error-checked |
| `rof FILE.ROF [--items CH1_V,CH1_C] [--period S] [--csv F]` | Read an Analyzer logger file from the USB stick (no supply needed): values in V / A / W, min / mean / max |

Examples:

```bash
python3 tools/psu.py --ip 192.168.20.x set CH1 12.5
python3 tools/psu.py --ip 192.168.20.x on CH1
python3 tools/psu.py --ip 192.168.20.x ramp CH1 8 5 --step 0.02 --dwell 0.5 --back --csv onoff.csv
python3 tools/psu.py --ip 192.168.20.x dip CH1 --base 12 --low 5 --hold 0.5 --repeat 3 --gap 10 --csv dips.csv
python3 tools/psu.py --psu dp711 set OUT 14
```

A crank profile for `arb` (header and `#` lines are skipped; each step 0.1 s or longer):

```
volts,amps,seconds
12.5,1,1
6.0,1,0.2
9.0,1,1.5
12.5,1,2
```

## Summaries

Every logged run (`meas --for`, `ramp`, `dip`, `pull`, `arb --start --log`, `analyzer --secs`) ends with a
summary, also after Ctrl-C, SIGTERM or an error:

- per channel: volts, amps and watts as min / mean / max over the run, and the energy in mWh (watts integrated
  over the readings' times);
- per step (each `dip`, `back`, `pulled`, ramp voltage ...): volts and amps min..max, in the order they came.
  So a dip shows the lowest voltage it reached, and a `pull` of CH1 with CH2 logged shows the current moving to
  CH2 (diode-OR hand-over). Runs with more than 40 steps (long ramps) print only the overall lines.

With `--csv run.csv` the same goes to `run_summary.csv` (columns ch, part, secs, readings, V / A / W
min / mean / max, mWh). The readings are polled over the LAN, a few per second: short events (the input caps'
charge at power-on, Wi-Fi bursts) fall between them. For those: the analyzer below, or the scope with a shunt.

## Analyzer (DP932A)

The supply's own Analyzer runs inside the supply, so LAN polling doesn't limit it (its sample rate isn't
documented: check on arrival with a known current pulse). Its **results can't be read over SCPI**: the
pulse counts and widths, and the plots, are only on the supply's screen, so the script saves the screen as a
BMP at the end. The logger file (`--rof D:/NAME.ROF` on a FAT32 USB stick, or `C:/` internal) can't be
downloaded over SCPI either: move the stick to the computer and read it with `psu.py rof`.

The stick must be **MBR** with one FAT32 partition: on a GPT stick (the Mac's default) the supply writes to the
hidden EFI partition. Format, from two runs on 2026-12-17 (fw 00.01.02): plain text, one row per line, one
`<number><prefix><unit>,` per analyzed item in the order chosen (` 0.505V, 0.375mA,-12.000uW,`), the prefix
changing per value (u / m / none); no header, time stamps or channel names. About 1 row per second in common
analysis, ~8..10 per second in pulse current analysis (not pinned); the last ~2 s before the stop are not
written, so stop a few seconds after the part that matters. The power column is its own reading (negative at no
load), not V x I. `--period` adds a time column from a row period you give; check it against a known event.

- **Pulse current analysis** (default, CH1 / CH2): counts pulses above `--up` A (and / or below `--low` A) and
  shows the width of the latest one. Examples: cold-start current against the 1.2 A OCP
  (`analyzer CH1 --up 1.0 --secs 20`, then switch the unit on), Wi-Fi / backlight peaks (`--up 0.4`),
  dropouts (`--low 0.02`).
- **Common analysis** (`--common`): a live / trend plot of up to three of `CH1_V CH1_C CH1_P CH2_V ...`.
- With `--secs` the script also logs V / A / W itself (with a summary), saves the screen (`--shot`, default
  `analyzer-<time>.bmp`) and stops the analysis; without it the analysis keeps running until
  `analyzer --stop`. The outputs are not touched.
- Commands from the DP900 Programming Guide 4.1; `:SYST:PRIN?` is described only as a "hexadecimal string",
  so the script takes an IEEE block, hex text or raw BMP bytes. Check on arrival which one it is.

## Safety

- Refuses to run if CH1 and CH2 are paired (series / parallel) or tracking is on: primary and backup must be
  independent.
- Voltages above `--vmax` (default 15 V; CH3 at most 6 V) are refused before anything is sent; settings are
  read back.
- `set` (and `ramp`, `dip`, `arb`, which call it first; `arb` after its `*RST`) puts on OVP 18.5 V (CH3 6.2 V) and OCP 1.2 A after
  50 ms on the DP932A. The DP711 path sets voltage and current limit only.
- Sequences (`ramp`, `dip`, `arb --start`) switch their output off at the end, on Ctrl-C, on SIGTERM and on
  any error, unless `--leave-on`. `pull` leaves the channel on (it was on before). `set`, `on`, `off` do only
  what they say.
- The DP932A can't make a reverse voltage: reversed backup stays a manual test with swapped leads.

## Timing

- Each `ramp` / `dip` step is a LAN command (~10..30 ms jitter). Steps of 0.1 s or longer: the `arb` timer.
- A step **down** on CH1 / CH2 is slow without load (datasheet < 400 ms to settle; the board's caps add to
  it), so a short dip may not reach `--low`. The log shows what was reached; the scope (`tools/scope.py`,
  preset `power`) shows the real shape. `pull` (output off) is the faster way to drop an input.
- The DP711 path reads V and A as two queries, so its log rows are slower.
