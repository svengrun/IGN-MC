# Rev B board test

Function test of an assembled rev B adapter board with [`revb_board.py`](revb_board.py): 21 checks in about 1.5 minutes, nothing to
touch while it runs. It ends with PASS or FAIL and names the function that failed. It is meant for boards that were machine
assembled and looked over by eye; it replaces measuring each board by hand.

## 1. What you need

| | Used on the first boards | Does |
|---|---|---|
| Two-channel supply | Rigol DP932A (LAN) | main and backup input |
| Second supply | Rigol DP711 (RS-232, 9600 baud) | lighting bus voltage |
| Two-channel generator | Rigol DG902 Pro (LAN) | left and right tach |
| Scope | Rigol MHO984 (LAN), one 10x probe | reads the discrete alert output |
| 2 USB to RS-232 adapters | real RS-232 levels, not 3.3 V TTL | the two simulated ignitions |
| LED with resistor for 12 V | | load on the discrete alert output |
| DA-15 plug with leads | | the only connection to the board |
| Core2 or CoreS3 | with the IGN-MC firmware (its web page's header must say **Adapter rev B**) | the unit on the board |
| Computer | Python 3.8 or newer with pyserial, on the same network | runs the test |

The commands are written for these instruments; other models need changes in the script. PlatformIO's Python already has pyserial:

```bash
PY=~/.platformio/penv/bin/python
```

## 2. Wiring

![Bench wiring](../adapter-board-revB/docs/board_test_wiring.svg)

| DA-15 pin | Signal | Goes to |
|---|---|---|
| 5 | main input | DP932A CH1 +, and the LED's + |
| 11 | backup input | DP932A CH2 + |
| 13 | ground | minus of DP932A CH1 and CH2, minus of DP711, generator ground, ground of both adapters, scope ground clip |
| 1 | discrete alert output | LED − (through its resistor) and the scope probe, CH1, on 10x |
| 2 | lighting bus | DP711 + |
| 7 | tach left | generator CH1, directly |
| 4 | tach right | generator CH2, directly |
| 15 / 8 | left ignition | left adapter: TXD to 15, RXD to 8 |
| 6 / 14 | right ignition | right adapter: TXD to 6, RXD to 14 |

Pins 3, 9, 10 and 12 stay empty. Where the pins are: [DA-15 pinout](../adapter-board-revB/docs/da15_pinout_revB.png).

**Before the first use, check pins 5, 11 and 13 with a meter:** plus on 5 and 11, minus on 13.

## 3. The unit

Set up once; it keeps its settings when it moves from board to board.

- **USB unplugged.** On USB it would run without the board, and the test stops with a message.
- **Wi-Fi page: Client,** on the same network as the computer. In AP mode the computer can't reach it.
- **Web page, Configuration:** discrete alert output *TD alarm*, RPM source *Tach pulses* (both are the defaults).
- Nothing to set on the screen before a run: with the tachs stopped the unit starts on its Config page by itself.
- Only one unit switched on. The script tries the addresses in `UNITS`; for another one use `--unit <address>`.

## 4. Running it

Check the bench first. This switches nothing on:

```bash
$PY tools/revb_board.py --check
```

Then the boards:

```bash
$PY tools/revb_board.py
```

1. Look the board over: solder joints of the DA-15 and the M-Bus header, no solder bridges. For a hand-soldered board do
   the multimeter check in [the assembly guide](../docs/assembly.md), step 4.
2. Put the unit on it and plug in the DA-15.
3. Enter the board number. **This switches the supplies and the generator on.** The screen goes dark and comes back a few times: normal.
4. Wait for `BOARD n: PASS` and `outputs off`. Swap the board only then.
5. Enter the next number, or press Enter alone to end.

Ctrl-C stops at any time and switches everything off. If the script says `NOT CONFIRMED OFF`, switch that instrument off by hand.

| Option | Does |
|---|---|
| `7` | tests only board 7 |
| `--summary` | lists all results so far |
| `--unit`, `--psu-ip`, `--gen-ip`, `--scope-ip` | network addresses |
| `--dp711`, `--left`, `--right` | serial ports (`ls /dev/cu.usb*` on a Mac) |
| `--out` | folder for the results |

The defaults are the addresses and ports of the bench it was written on (constants at the top of the script and of `psu.py` / `scope.py`).

## 5. What it checks

In this order. A short, a board that doesn't start or a wrong set-up stops the test at once; any other FAIL is noted and the test goes on.

| Check | How | Pass |
|---|---|---|
| Main input / backup input, no short | 5 V with a 50 mA limit, too low for the converter to start: the unit gets nothing | holds above 4.9 V |
| Starts on the main input | 12.5 V, limit 0.5 A | unit on the network within 45 s |
| Unit sees a rev B board | the strap on the board | adapter B |
| 5 V at the unit | read by the unit's power chip | 4.75 to 5.20 V |
| Bus voltage reading | unit against the supply | within 0.35 V |
| RS-232 left / right, both directions | the two simulators hold different values (max ADV 20 / 23) | each side shows its own |
| Lighting bus input | 0, 7 and 14 V | within 0.35 V |
| Discrete alert output | switched on by the unit for 5 s | below 0.5 V, then high again |
| Backup takes over / main takes over | the other input is switched off | keeps running, no restart |
| Tach inputs | 60 Hz, 0 / 10 V on both | 1800 ± 15 rpm |
| Timing difference | right side 3° late | +3.0 ± 0.5°; swapped sides would read −3 |
| Ignition data stream | frames in 5 s | at least 15 per side |
| CHECK IGNITION | right side 7° late, then 3° | discrete alert output on, then off |
| Tach switches at 1.95 / 4.90 V | both levels just outside the calculated switching range | 1800 ± 15 rpm |
| Tach ignores 3.0 V | 0 / 3.0 V | 0 rpm |
| Switches off cleanly | main input alone, down in 0.03 V steps | between 5.8 and 7.2 V |
| Switches on again | back up in 0.03 V steps | at most 8.0 V and at least 0.4 V above off |
| Restarts by itself | back to 12.5 V | exactly one restart |

The limits come from the parts' tolerances ([`revb_calc.py`](../adapter-board-revB/calc/revb_calc.py)) plus the accuracy of the unit's readings.

**What a PASS doesn't say:** not tested are the 5 V over-voltage cut-off, a short on the discrete alert output, reversed inputs, heat, vibration, radio
noise and long running. If a converter failed with too much voltage, only that untested cut-off would protect the unit.

**Highest values used:** 12.5 V / 0.5 A on the inputs, 14 V / 0.1 A on the lighting bus, 10 V on the tachs.

## 6. Results

- `logs/bench/revb/board-<n>-<time>.txt`: every check, the test version and the unit's log.
- `logs/bench/revb/boards.csv`: one line per run with the measured values.

`logs/` isn't in the repository.

### Results captured during development

Measured with this test on four boards of the first production run (December 2026), with a CoreS3 as the unit. All passed. Use them as
reference values for your own boards:

| Board | Off | On | 5 V at the unit | 7 V reads | 14 V reads | 3° reads |
|---|---|---|---|---|---|---|
| 1 | 6.48 V | 7.23 V | 4.96 V | 6.90 V | 13.93 V | +3.0° |
| 2 | 6.51 V | 7.14 V | 4.93 V | 6.89 V | 13.92 V | +3.0° |
| 3 | 6.60 V | 7.32 V | 4.97 V | 6.90 V | 13.94 V | +3.0° |
| 4 | 6.60 V | 7.26 V | 4.93 V | 6.89 V | 13.92 V | +3.0° |

A second run on board 4 gave the same values within 0.01 V. A board that passes but sits well away from these values deserves a second look.

## 7. When it doesn't pass

Check that lead first, then run the board again. If it fails again, put a board that passed on the same leads: if that passes, it's the board.

| Message | Look at |
|---|---|
| `... doesn't answer` | instrument on? address or port right (`--check`)? |
| `simulator ... didn't start` | adapter plugged in, or another simulator using the port |
| `unplug its USB` | USB cable on the unit, or another bench unit switched on |
| `a setting of the unit` | web page, Configuration: discrete alert output TD alarm, RPM source Tach pulses |
| `test equipment` | an instrument stopped answering: not the board |
| input, no short | plus and minus swapped or touching at the plug; then D2 / D12, C1 and the TVS diodes |
| starts on the main input, current about 0.1 A | the unit runs but isn't on the network: AP mode? |
| starts on the main input, hardly any current | unit not seated on the M-Bus; then U1, U6 |
| unit sees a rev B board | M-Bus header solder joints; old firmware; then the strap resistor R18 |
| RS-232, `no answer` | TXD / RXD swapped on that side; TTL cable instead of RS-232; then U2 (left) or U3 (right) |
| RS-232, `left / right swapped` | the two adapters are swapped |
| lighting bus input | DP711 output, pin 2; then Q2 |
| discrete alert output, `NOT LOW` | pin 1; then U7, Q1 |
| discrete alert output, off reads near 0 V | LED or its supply lead missing, LED the wrong way round |
| backup takes over | pin 11; then D12 |
| tach inputs | generator lead, pin 7 or 4; then U8 / U9 and their dividers |
| timing difference reads −3 | the two generator leads are swapped |
| switches off / on | R1 / R15 divider at U1 (EN), or a high-resistance supply lead |

Part positions are in the [schematic](../adapter-board-revB/schematic/IGN-MC_adapter_revB_schematic.pdf).

## 8. Changing the test

`tools/test/revb_board_test.py` runs the script against a simulated bench: a good board and one board per fault, plus wrong set-ups. It
needs no instruments, takes under a second and also runs on GitHub:

```bash
python3 -m unittest discover -s tools/test -p "*_test.py"
```

After changing a check or a limit: run it, raise `VERSION` in the script, then test a board that is known to be good.
