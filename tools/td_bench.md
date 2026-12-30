# TD bench test (`tools/td_bench.py`)

`td_bench.py` tests IGN-MC's timing divergence (TD) without an engine. A Rigol
DG902 Pro two-channel generator stands in for the two tach signals. The script sets rpm,
phase and waveform on the generator and reads the unit's `TD:` log lines over USB (Core2 or CoreS3).

## Setup

**Generator:** Rigol DG902 Pro, firmware 00.02.02.00.03, on the network. SCPI is on
port 5025, and the default address is `192.168.20.37` (`--ip`).

**Wiring:**

| Generator | Adapter board (DA-15) |
|---|---|
| CH1 | left tach input (pin 7) |
| CH2 | right tach input (pin 4) |
| ground | GND (pin 13) |

If CH1 is on the right tach input, pass `--left-ch 2`.

**Signal:** square wave. Set its levels by hand on the panel, or with `--levels HIGH,LOW`
(both channels; refused if the voltage on a high-Z input would exceed `--max-high`, default 10 V: a
50 Ω load setting doubles it; outputs are off while it changes them and stay off if the read-back
doesn't match). The DG902 clamps to ±10 V (load INF) or ±5 V (load 50) without an error, which is
why the read-back is checked (bench 2026-12-14). Without `--levels` / `--load` the script doesn't
touch levels or load. Rev B's tach input switches on at 3.06–4.85 V and off at 1.99–3.21 V on the
line, so use a high level well above 5 V (for example `--levels 10,0 --load INF`).

**The unit (Core2 or CoreS3):**
- IGN-MC firmware, connected over USB. A CoreS3 needs `--port /dev/cu.usbmodem...` (the
  default pattern finds only a Core2).
- "Log to USB serial" on (Setup page). Without it there are no `TD:` lines, and the script
  stops. A new unit has it off; to tick it, switch the generator outputs off first (above
  50 rpm the engine lock blocks the Setup page).
- Tach ppr 2 on both sides, the default.

**Python:** the PlatformIO one, which has pyserial:

```bash
~/.platformio/penv/bin/python tools/td_bench.py --check
```

**Before the tests start**, the script:
1. Reads `*IDN?` and stops unless the generator is a DG902 Pro.
2. Opens the unit's USB port (`/dev/cu.usbserial-5C*`, or `--port`). On macOS this restarts
   the unit, so the script waits up to 10 s for `TD:` lines.
3. Stops if no `TD:` lines come. The usual cause is generator outputs that are off.

**At the end**, the script puts back the frequency, phase, output state and frequency coupling
it found. After a waveform or sequence test it also restores the burst, modulation and sweep
settings, and checks that the levels and waveform haven't changed.

## What the unit reports

One `TD:` line per second while a tach turns, and one at once whenever the TD state changes:

```
TD: 123.456 L1800 R1805 TD +1.2 Ok G0/0
```

The fields are: seconds since power-on, left and right rpm, the TD reading in crank degrees,
the state, and glitch counts. A reading of `--` means the TD isn't armed.

**Sign:** + means the LEFT side leads, so the right pulse comes later. At 2 ppr, one crank
degree is two generator degrees. Rpm to generator frequency is rpm × 2 / 60, so
1800 rpm = 60 Hz.

**States:**
- **Ok:** armed, no alarm.
- **Alarm:** the reading has been above 6° for 2 s; it clears below 4°.
- **Low:** below 450 rpm.
- **Settling:** the first 1 s after a restart of the average.
- **LeftLost / RightLost:** one side has had no pulses for 1 s while the other runs.
- **NoSignal:** no pulses on either side.
- **RpmDiffer:** left and right rpm are more than 10 % apart.
- **PprMismatch:** the two sides' ppr settings differ.

**Zeroing:** the channels' relative phase is unknown until an Align Phase. Most tests
therefore first move the right channel's phase until the reading is 0, then measure how known
changes move it. That tests the response, not the absolute zero.

## Running it

| Command | Runs | Time |
|---|---|---|
| `--check` | Both links only; nothing is written | seconds |
| (no option) | Main tests | about 5 min |
| `--aligned` | Main tests, plus the absolute reading after Align Phase | about 5 min |
| `--drift` | Main tests, plus 1800 / 1801 rpm | about 5.5 min |
| `--outputs` | Only the output on/off test | under 1 min |
| `--waveform` | Missing pulses and phase jitter | about 8 min |
| `--batch` | Dropouts, sweeps and rough idle | about 10 min |
| `--dropouts` | Only the dropouts | about 4 min |
| `--rough` | Only the rough idle | about 3 min |
| `--soak MIN` | Fixed 1800 rpm and 3° for MIN minutes | MIN |
| `--magcheck` | One mag check, recorded only | about 1 min |
| `--levels H,L` / `--load L` | Set levels / load first (with a test, or alone with `--set-only`) | seconds |
| `--scpi CMD` | Any generator command first (repeatable); with `--set-only` nothing else runs | seconds |

For example:

```bash
~/.platformio/penv/bin/python tools/td_bench.py --batch | tee logs/bench/batch-$(date +%F).txt
```

**Results:** each check prints `PASS` or `FAIL`, and `note` lines are for information. The
last line is `ALL PASSED` or `n FAILED`. The exit code is 1 if anything failed.

`SCPI` lines are generator errors. -350 "Queue overflow" is how this generator reports a
command it refuses in its current mode (see Generator notes).

## Main tests (no option)

The main tests couple CH2's frequency to CH1 (ratio 1), so both channels change rpm at the
same moment and their phase holds. RPM differ and drift switch the coupling off while they run.

### Phase direction (1800 rpm)

Moves the right channel +20 generator degrees and expects the reading to move 10° one way or
the other. This sets which way the later tests steer. A failure here stops the run.

The note line says which side a positive CH2 phase reads as leading. With CH2 on the right,
it says RIGHT.

### Absolute reading (`--aligned` only)

Sets both phases to 0, sends Align Phase, and notes the reading. This is for information
only; the bench gave +0.05°.

### Accuracy

At 500, 900, 1800, 2400 and 2800 rpm, the test zeroes the reading and then sets offsets of
0, +2, −2, +5 and −5°. It checks:
- each reading within 0.5° of the offset, after 8 s to settle;
- both rpm values within 1 % of the set rpm.

### Arming

- 460 rpm: armed (Ok or Alarm) within 10 s.
- 440 rpm: Low within 6 s.

### Alarm (1800 rpm)

The test zeroes, waits for Ok, and then:

| Offset | Expected |
|---|---|
| 4.5° for 5 s, then 5.5° | no alarm within 6 s |
| 7° | alarm within 10 s (the time is printed) |
| 5° for 6 s | the alarm holds (hysteresis) |
| 3° | the alarm clears |

### RPM differ

1800 / 2100 rpm shows RpmDiffer within 6 s.

### Outputs off / on (1800 rpm, also `--outputs`)

1. Right output off: RightLost within 4 s, and right rpm reads 0. Output on: armed again
   within 8 s.
2. The same on the left side.
3. Both outputs off: NoSignal. Both on: armed again.

### Drift (`--drift` only)

1800 / 1801 rpm for 25 s, every line printed. One rpm of difference slips 6°/s, so the
reading runs through the whole range. This is for information only.

## Waveform tests (`--waveform`)

The main tests use clean, regular pulses. The waveform tests make one channel's signal
imperfect and check what the TD does with it. Everything runs at 1800 rpm (60 pulses/s per
side).

The run starts with two steps:
1. **Absolute reading** after Align Phase, as with `--aligned`.
2. **Phase direction check**, so the script knows which way to steer.

### How the TD pairs pulses

Both tests aim at how the TD turns pulses into a reading:
- **Placing:** each right pulse is placed between the two left pulses around it. Its position
  in that interval gives the phase.
- **Rejecting:** a pair is thrown away if:
  - the left period jumps more than 25 % from the previous one (a missed left pulse);
  - the left and right periods differ by more than 10 %;
  - the rpm is below 450.
- **Averaging:** the pairs that are left go into an average with a 1 s time constant.
- **Restarting:** after 0.5 s without a valid pair the average restarts, and it needs 1 s of
  settling before it is armed again.

### Missing pulses (burst mode)

**What it simulates:** a tach pulse that never arrives, for example from a weak or noisy
signal or a bad connection.

**How:** burst mode plays a set number of pulses and then leaves out one period:
- 31 pulses, 1 missing: 1 pulse in 32 lost (3 %), a rare dropout.
- 3 pulses, 1 missing: 1 pulse in 4 lost (25 %), a very poor signal.

This runs first on the left channel and then on the right. The other channel does the
steering: it moves the reading to 0, then +5°, −5° and back to 0, so the burst channel is
left alone.

**Why both sides are tested:** a lost pulse hits the TD differently on each side.
- **Left pulse lost:** the interval around the next right pulse spans two periods. Placed
  between those left pulses, that right pulse would give a wrong phase. The 25 % period-jump
  check has to catch this, both on the long period and on the normal period after it.
- **Right pulse lost:** one interval simply has no right pulse. That's one sample fewer and
  should not matter.

**Pass:** every reading within 0.5° of the steered offset, with the TD armed. A missed pulse
must neither move the reading nor raise the alarm. Bench result: all pass, within 0.3°.

### Phase jitter (information only)

**What it simulates:** pulses that don't come exactly on time, wobbling back and forth around
their right position, for example from a noisy pickup or an unsteady trigger edge.

**How:** phase modulation on the right channel only, at 13.7 Hz. That isn't a simple fraction
of the 60 Hz pulse rate, so successive pulses hit different points of the modulation. The left
channel stays clean and holds the reading near 0. Two kinds:
- **Sine:** a smooth, regular wobble.
- **Noise:** random jumps.

**What it shows:** two effects.
1. **Averaging:** jitter that averages out should leave the mean near 0, with the spread
   showing how much the 1 s average lets through.
2. **Period check:** jitter also changes the right side's pulse-to-pulse period. With sine
   modulation the largest change per pulse is about 0.8 % per crank degree of deviation.
   Once that exceeds 10 %, pairs are rejected for "periods differ", and the TD is armed less
   often or not at all.

| Sine deviation | ±1° | ±5° | ±15° | ±30° | ±45° |
|---|---|---|---|---|---|
| Largest period change | 1 % | 4 % | 12 % | 24 % | 36 % |
| Bench result | fine | fine | fine, mean +0.6 | mean −5.2 | false alarm |

| Noise deviation | ±1° | ±5° | ±10° | ±15° |
|---|---|---|---|---|
| Bench result | fine | fine | armed 25 % of the time | never armed (RpmDiffer) |

The period changes are worked out from the modulation, not measured.

Each step prints:
- the share of `TD:` lines that were armed;
- the mean and the spread (max − min) of the reading;
- the states seen.

**Why there is no pass / fail:** jitter on one side only isn't what an engine does. Engine
roughness moves both sides together; that's the rough idle test in `--batch`. This test
shows where the TD stops coping, not a requirement.

**Open questions:**
- Why the mean moves with large sine jitter (+0.6 at ±15°, −5.2 at ±30°).
- Why noise at ±15° shows RpmDiffer.

## Batch tests (`--batch`)

The batch runs the dropouts, the sweeps and the rough idle, in that order. If one test stops
on an error, the others still run.

The dropouts and the rough idle play a table of pulses per channel as a sequence. The script
uploads each channel's table point by point, starts both, and sends Align Phase so that they
play in step. The 3° offset is built into the tables. Uploading takes a while; progress shows
as `note` lines.

### Dropouts (also `--dropouts`)

One side's pulses stop for 0.2, 0.4, 0.6, 0.9, 1.2 and 1.5 s, first on the right side and
then on the left. That's 12 dropouts in one table, with the right side 3° later throughout:
- a 6 s lead section at 1650 rpm;
- then one section per dropout, at 1680, 1710, ... rpm (30 rpm apart), with 2 s before the gap
  and 5 s after it. The rpm shows which dropout a `TD:` line belongs to.

Each dropout passes if there is no alarm, it ends in Ok, and the last readings are
3.0 ± 0.5°. The line prints the states seen. Expected:
- **0.2 and 0.4 s:** Ok throughout.
- **0.6 and 0.9 s:** Low, then Settling, then Ok. The average restarts after 0.5 s without a
  valid pair.
- **1.2 and 1.5 s:** Low, then LeftLost or RightLost, then Low, Settling and Ok. Tach lost
  comes after 1 s.

### Sweeps

Both channels sweep 700 → 2700 → 700 rpm in step (linear, held for 2 s at each end), once at
1000 rpm/s and once at 4000 rpm/s. Each sweep passes if the TD is armed, there's no alarm, and
every reading is within ±1°.

### Rough idle (also `--rough`)

The same random pulse-to-pulse variation on both channels, with the right side 3° later. One
48 s table holds six 8 s parts:

| Rpm | 1000 | 1040 | 1080 | 1120 | 1160 | 1200 |
|---|---|---|---|---|---|---|
| Period variation | 0 % | ±2 % | ±5 % | ±8 % | ±12 % | ±20 % |

The script prints one row per part: lines, % armed, mean, range and states. Pass: the `TD:`
rpm matches the table, and the steady 1000 rpm part reads 3.0 ± 0.5°. Bench result: all parts
armed 100 %, mean +2.95 … +3.03.

## Soak (`--soak MIN`)

The soak runs at 1800 rpm with a 3° offset (after Align Phase) for MIN minutes. It prints any
event as it happens:
- a state other than Ok;
- a reading more than 0.5° from 3;
- no `TD:` lines for 5 s;
- a gap of more than 1.5 s between lines;
- a restart (time going backwards).

It prints a summary every 10 minutes. Pass: Ok throughout, no stalls or restarts, and the
reading always within 0.5° of 3.

Turn on SD logging and open the web page to load the unit at the same time. Bench result:
90 min, 5390 lines, all Ok at +3.0.

## Mag check (`--magcheck`)

This records the TD through one mag check, without judging it. The sequence:

| Key | Side off | Time | Rpm |
|---|---|---|---|
| Both | none | 3 s | 1800 |
| L | right | 0.5 s | 1730 |
| R | left | 2 s | 1730 |
| L | right | 2 s | 1730 |
| Both | none | 12 s | 1800 |

The side that's off keeps sending tach pulses, shifted by about 17°. This test sends them later. Flight logs from two
aircraft show them earlier; the size of the swing is the same, only the sign is mirrored.
Whenever the key isn't on both, the rpm is 70 lower. Only the relative phase matters to the
TD, so the right channel's phase stands in for whichever side is off. Frequency coupling is on.

The test prints each key change, every `TD:` line under it, and a summary: reading and rpm
range, states, and where the alarm came, if it did. The phase direction check before it is
the only PASS line.

Bench result: −11.2 … +12.0°, no alarm (never 2 s above 6°), and back to 0.0 about 4 s after
both. On the engine, with steps of about 3 s, the alarm did come.

## Generator rules

**The script writes only:**
- frequency, phase, Align Phase, output on/off and frequency coupling;
- with `--waveform`, `--batch`, `--rough` or `--dropouts` also: burst, phase modulation,
  sweep and sequence.

**It never writes** voltages, offset or load.

## Generator notes (DG902 Pro, firmware 00.02.02.00.03)

Found while writing these tests:

**Errors**
- -350 "Queue overflow" means a command was refused in the current mode, one error per
  command. `cmd()` reads the error queue before and after each command, so an error is
  printed with the command that caused it.

**Phase and coupling**
- Setting the two channels' frequency one after the other, 0.1 s apart, shifts their relative
  phase at random. Frequency coupling (`:SOUR1:FREQ:COUP:MODE RAT`, `:RAT 1`, `:STAT ON`)
  changes both at once.
- With coupling on, a CH2 phase offset still works, and switching coupling on lines the
  phases up.
- The coupling ratio has 3 decimals, so 1801 / 1800 can't be coupled.
- A phase set during a sweep is refused. Align Phase and sweep off work during a sweep.

**Burst**
- After burst mode is switched off, the channel stays silent until its frequency is set again.

**Sequence mode**
- `:FUNC:SEQ:STAT ON` takes 1–2 s. Until `:FUNC:SEQ:STAT?` reads 1 on that channel, every
  `:FUNC:SEQ` command is refused.
- Switching sequence mode on or off, on either channel, turns both outputs off.
- Upload and `:APPL` one channel's table before uploading the next. Otherwise both channels
  play the second table.
- Two sequences start at a random offset. It's new on every output on and fixed while they
  run. `:SOUR1:PHAS:SYNC` lines them up.
- `FREQ?` shows the base function's value in sequence mode, not the playback rate. The clear
  command is `:FUNC:SEQ:LIST:CLEAR`.
- `:FUNC ARB` plays a built-in waveform, not the uploaded table.
