# revb_power.py: rev B adapter power tests

Runs the rev B power bench checks with the DP932A on both power inputs, and watches the
unit over Wi-Fi. Built on `tools/psu.py` (same supply class, OVP / OCP, Guard: outputs off on exit, Ctrl-C or
SIGTERM).

**Status (2026-12-24):** used on the first rev B board with a CoreS3 and a Core2: off / on 6.44 / 7.12 V (backup 6.48 / 7.12), dips and
pulled inputs as expected. The changed slow approach before the hover check hasn't been rerun, and the DP932A's timer once didn't
play the `crank` profile: the script now fails such a run. The profile was then sent step by step instead.

## Setup

| DP932A | DA-15 |
|---|---|
| CH1 | pin 5, primary |
| CH2 | pin 11, backup |
| negatives | pin 13 |

- The unit's **USB unplugged** (USB power keeps it running), except for `calibrate`.
- Wi-Fi client mode on the bench LAN; `--unit-ip` is its address (the client QR on the Wi-Fi page shows it).
  Without `--unit-ip` the tests still run, but restarts and the bus reading can't be seen: those checks print
  INFO instead of PASS / FAIL.
- Screen brightness and Wi-Fi as wanted for the load; there's no API to set the brightness, so for the
  full-load pull set it to 100 % on the device first.

## How the unit is watched

- **Powered:** the DP932A's current above `--idle-a` (0.03 A; running is ~0.07..0.2 A, off is microamps).
- **Running / restarts:** `/api/state` answers; `/api/log`'s byte position starts over after a restart and a
  `PW: ... Start: reset ...` line comes first. Either counts as a restart (one per 5 s at most).
- **Bus reading:** `bus` in `/api/state` (0.1 V steps).

## Tests

```bash
python3 tools/revb_power.py --psu-ip 192.168.20.x --unit-ip 192.168.20.y onoff
python3 tools/revb_power.py --psu-ip 192.168.20.x --unit-ip 192.168.20.y all
```

| Test | Does | Pass |
|---|---|---|
| `onoff` | Per input (other off): from 9 V down in `--step` (0.02 V) every `--dwell` (0.5 s) until the current drops, then up until it comes back; hover 50 mV above and below the off point for `--hover` s | off point 5.8..7.2 V at the DA-15; on point >= 0.4 V above it and <= 8.0 V; above: stays on, no restart; below: stays off; no switching while hovering |
| `diode-or` | CH1 12 / CH2 13 V and the other way: current share; then pull the carrying input (12.5 V, the other at 12.0) for 3 s and back | the higher input carries >= 80 %; no restart on either pull (the other input's lowest current while pulled is printed) |
| `backup` | CH2 12.5 V alone for 12 s, then both off | runs; bus reading 11.5..12.7 V (diode drop); off after |
| `dips [--backup]` | From 12 V on CH1, dips to each of `--depths` (7 .. 0 V) for each of `--holds` (0.2, 0.5, 2 s), `--gap` s apart; prints a depth x hold table (rode through / N restarts / stuck OFF) | running 30 s after every dip (rode through or one clean restart); none stuck off (after a stuck one: inputs off 5 s and on again, then the matrix goes on). `--backup` (CH2 held at 12.5 V): no restart at all |
| `crank FILE.csv [--backup] [--lead S]` | All inputs off (the timer upload resets the supply), then the DP932A's built-in timer plays the profile on CH1 (rows `volts,amps,seconds`, steps >= 0.1 s, as `psu.py arb`) after `--lead` s (40) at its first voltage, so the unit starts on CH1 first (with `--backup` it starts on CH2 before); logged at 0.1 s | running at the end of the lead; without backup: at most one restart, running after; with backup: no restart |
| `calibrate --port DEV [--meter]` | CH1 at 11 / 12.5 / 14 V, the unit's USB `bus` line (pin mV) 3 times each; straight-line fit | residual < 20 mV; prints k and offset for `BusVoltage.cpp` (rev B constants). `--meter` asks for a meter reading at the DA-15 at each point (else the supply's own reading) |
| `all` | onoff, diode-or, backup, dips (no backup) | |

Options before the test name: `--vmax` (15 V), `--amps` (1.0 A limit), `--idle-a`, `--step`, `--dwell`,
`--hover`, `--gap`, `--depths 6,5,4.5,4`, `--holds 0.2,2`, `--logdir` (logs/bench/revb), `--leave-on`.

Each run writes `revb-power-<time>.log` (every PASS / FAIL / INFO line) and the on/off ramps as CSV with a
`_summary.csv` into `--logdir`; it ends with ALL PASSED or "N of M FAILED" (exit code 1).

## Limits

- The supply's readings are polled over the LAN (a few per second): the ramp finds the off point to within one
  step, but a dip's real depth at the DA-15 isn't seen below ~50 ms (the supply's own slew and the unit's input
  caps decide it). Scope the input and the 5 V for the short dips (`scope.py preset power`).
- A dip is set by the supply, so its fall and rise are the DP932A's slew (not a real cranking edge).
- A restart shorter than one poll (0.3 s) plus the unit's start-up isn't missed: the web log starts over.
  A unit that stays off is "stuck OFF" (no answer within 30 s).
- `diode-or` shares are only meaningful once the load is steady; the fake splits current equally within 50 mV.
