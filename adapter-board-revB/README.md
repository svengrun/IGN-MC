# IGN-MC adapter board PCBA, rev B

An adapter board that plugs into the M-Bus of an M5Stack Core2 or CoreS3 and connects it
to two Emagair E-Mag / P-Mag ignitions through one DA-15 connector. It is the successor of
rev A and fits the same panel adapter and harness:

- two RS-232 ports (TI TRS3221E, not isolated, shared ground)
- two tach inputs (divider, zener clamp and 74LVC1G14 Schmitt trigger)
- a 5 V buck converter (AP63200) with an eFuse (TPS259470A) that powers the Core2 / CoreS3 from the aircraft bus
- a second, backup power input (diode-OR with the main input)
- a discrete alert output (protected low-side switch) for a warning light, annunciator or EFIS discrete input
  (its signals are called STATUS in the schematic)
- a dimmer input that reads the panel lighting bus
- a bus-voltage sense line for the Core2 / CoreS3

The first rev B production run was made in December 2026 (JLCPCB, 5 boards). Since then eleven parts have moved slightly to
give more room between them (see [Changes since the first run](#changes-since-the-first-run)); the circuit is the same.

**Status:** no board has been built with the new spacing yet. First board of the first run bench-tested with a CoreS3 and a Core2 on 2026-12-23 / 24, including a 90-minute run.
Boards 2 to 4 passed the automatic function test ([`tools/revb_board.py`](../tools/revb_board.md)) on 2026-12-24. Values below are design values, except in [Measured](#measured-first-board).

## What you need

| To | Use |
|---|---|
| order the board | the three files and the steps in [Ordering](#ordering-jlcpcb) |
| finish it | J1 and J2, [soldered by hand](#hand-soldered-parts) |
| check it with a multimeter | [Assembly guide](../docs/assembly.md), step 4 |
| understand or repair it | [How the board works](docs/how_it_works.md): every circuit explained, with fault finding and repair |
| test every function | [Board test](../tools/revb_board.md): needs bench instruments and a unit with the IGN-MC firmware |

The other files are for repairs, for an enclosure or for changing the design.

## Changes from rev A

Measured results for both boards side by side: [test report, rev A and rev B compared](docs/IGN-MC-adapter-revA-revB-report.pdf) (PDF).

| Change | Why |
|---|---|
| Backup power input on DA-15 pin 11, Schottky diode-OR with pin 5 | Keeps the unit running from a separate battery (covers the cranking dip) |
| Buck EN divider: clean off below ~6.5 V, on above ~7.35 V | Rev A could leave the unit latched off after a slow brownout |
| Buck set to 5.0 V; output Schottky replaced by a TPS259470A eFuse | More 5 V at the unit (rev A ~4.9 V), cut-off above 6.0 V, current limit, reverse blocking |
| Tach inputs without optocouplers (H11L1 removed) | ~0.2 mA load instead of ~5 mA, so a tach line shared with an EFIS keeps its level; no double edges at idle |
| Discrete alert output on DA-15 pin 1 | Warning light, annunciator or EFIS input driven by the firmware |
| Dimmer input on DA-15 pin 2 | Screen brightness from the panel lighting bus |
| Rev A / B strap (4.7k pull-down on M-Bus 10) | Lets the firmware tell rev B from rev A |
| 15 test pads, pin numbers and side labels on the silkscreen | Bench checks and returned units |
| ENIG finish | U6's 0.45 mm pin pitch |

Unchanged: outline, holes, J1 / J2 positions, RS-232 wiring, bus-voltage divider, input
polyfuse and TVS. Rev A harnesses work on rev B without changes.

## Board

| | |
|---|---|
| Size | 50 x 50 mm, 2 mm corner chamfers (same as rev A) |
| Layers | 2 |
| Thickness | 1.6 mm |
| Material | FR-4 |
| Copper | 1 oz outer |
| Finish | ENIG |
| Colour | green mask, white silkscreen |
| Vias | 0.3 mm hole, covered by the solder mask (tented). First run: also epoxy filled and capped |
| Holes | 4 x M2 (mounting tabs), 2 x M3 (Core2 screws) |
| Assembly | 77 SMT parts on both sides (34 top, 43 bottom) |
| Hand soldered | J1 (DA-15), J2 (M-Bus header) |
| Not fitted | R26, R27, R28 ([optional pull-ups](#optional-parts-not-fitted)) |
| Test pads | 15, bare copper, no part to fit ([list and picture](#test-pads)) |

## Folder contents

| Folder | File | Use |
|---|---|---|
| `fabrication/` | [`IGN-MC_adapter_revB_gerber.zip`](fabrication/IGN-MC_adapter_revB_gerber.zip) | Gerbers and drill files (EasyEDA Pro 4.1). Upload as is to JLCPCB or another fab. |
| `assembly/` | [`IGN-MC_adapter_revB_BOM.csv`](assembly/IGN-MC_adapter_revB_BOM.csv) | Parts list with LCSC numbers, ready to upload to JLCPCB. J1 and J2 are not in it (hand soldered, see below). |
| `assembly/` | [`IGN-MC_adapter_revB_CPL.csv`](assembly/IGN-MC_adapter_revB_CPL.csv) | Pick-and-place, **with the rotation corrections already applied** (see [below](#if-you-export-the-placement-file-yourself)). |
| `assembly/` | [`preview_top.svg`](assembly/preview_top.svg), [`preview_bottom.svg`](assembly/preview_bottom.svg) | Drawings of the assembled board, unit side and DA-15 side. Use them to check part rotations. |
| `schematic/` | [`IGN-MC_adapter_revB_schematic.pdf`](schematic/IGN-MC_adapter_revB_schematic.pdf) | Schematic, one page, with design notes. |
| `source/` | `IGN-MC adapter PCBA rev B/` | EasyEDA Pro project in the folder format (`.eprj3`, one JSON-line file per document, readable in a diff). Same circuit as the first run (51 nets); eleven parts have moved slightly since, see [Changes since the first run](#changes-since-the-first-run). The schematic was tidied after the order (one ground symbol moved, unconnected import leftovers removed, a note added). See [EasyEDA project](#easyeda-project). |
| `3d/` | [`IGN-MC_adapter_revB_board.step`](3d/IGN-MC_adapter_revB_board.step) | Board with all part models, for enclosure design (18.7 MB). |
| `docs/` | [`how_it_works.md`](docs/how_it_works.md) | How every circuit works, what to measure on a good board, fault finding and repair. |
| `docs/` | `circuit_*.svg`, [`tach_input.svg`](docs/tach_input.svg), [`mbus_pinout.svg`](docs/mbus_pinout.svg), [`load_test.svg`](docs/load_test.svg) | Drawings used in that guide. |
| `docs/` | [`part_directions_revB.png`](docs/part_directions_revB.png) | Pin 1 and diode stripes, for repairs. |
| `docs/` | [`da15_pinout_revB.png`](docs/da15_pinout_revB.png), [`block_diagram_revB.png`](docs/block_diagram_revB.png) | DA-15 pinout and block diagram. |
| `docs/` | [`IGN-MC-adapter-revA-revB-report.pdf`](docs/IGN-MC-adapter-revA-revB-report.pdf) | Test report: rev A and rev B compared on the bench. |
| `docs/` | [`test_pads_revB.png`](docs/test_pads_revB.png) | Where the test pads and the unpopulated parts are. |
| `docs/` | [`measuring_points_revB.png`](docs/measuring_points_revB.png) | Which pad to touch on parts without a test pad. |
| `docs/` | [`board_test_wiring.svg`](docs/board_test_wiring.svg) | Bench wiring for the [board test](../tools/revb_board.md). |
| `calc/` | [`revb_calc.py`](calc/revb_calc.py), [`revb_calc_output.md`](calc/revb_calc_output.md) | Design calculations (switch-off points, 5 V rail and eFuse limits, strap, dimmer, tach thresholds) at typical and worst-case tolerances. Python 3, no packages needed: `python3 revb_calc.py`. |

## Ordering (JLCPCB)

You need these three files. Upload them as they are:

| | File | Upload it in |
|---|---|---|
| 1 | [**Gerbers**: `IGN-MC_adapter_revB_gerber.zip`](fabrication/IGN-MC_adapter_revB_gerber.zip) (don't unzip) | step 1 |
| 2 | [**Parts list (BOM)**: `IGN-MC_adapter_revB_BOM.csv`](assembly/IGN-MC_adapter_revB_BOM.csv) | step 4 |
| 3 | [**Placement file (CPL)**: `IGN-MC_adapter_revB_CPL.csv`](assembly/IGN-MC_adapter_revB_CPL.csv) | step 4 |

To download one, click its name, then the download button (arrow pointing down) at the top right of the file. Download all three at the same time:
they only fit together if they come from the same version of this folder.

JLCPCB doesn't fit the two connectors. Order [J1 and J2](#hand-soldered-parts) separately and solder them yourself.

### Step 1: Upload the Gerbers
On [jlcpcb.com](https://jlcpcb.com), start a quote and upload the Gerber zip. It should say "Detected 2 layer board of 50×50mm".

### Step 2: Board settings
Choose the quantity you want, set these, and leave everything else as it is:

| Setting | Choose | Why |
|---|---|---|
| Base Material, Layers | FR-4, 2 | |
| PCB Thickness | 1.6mm | the frame is made for it |
| PCB Color, Silkscreen | Green, White | any colour works |
| Surface Finish | **ENIG** | U6 has very fine pins and needs flat pads |
| Outer Copper Weight | 1 oz | |
| Via Covering | Tented | filled vias aren't needed and cost more |
| Min via hole size/diameter | 0.3mm | |
| Mark on PCB | Remove Mark | no order number on the board |
| Confirm Production file | Yes (optional) | you see the final board files before they are made |

### Step 3: Assembly settings
Turn on **PCB Assembly**, then set:

| Setting | Choose | Why |
|---|---|---|
| PCBA Type | Standard | |
| Assembly Side | **Both Sides** | 34 parts on top, 43 on the bottom |
| Edge Rails/Fiducials | Added by JLCPCB | |
| Confirm Parts Placement | **Yes** | you see the placement before the boards are built |
| Parts Selection | By Customer | |
| Depanel boards & edge rail before delivery | **Yes** | JLCPCB removes the rails for you |
| Solder Paste | High temp. | |
| Conformal Coating | No | it would get in the way when you solder J1 and J2 |

The message that the board size changes to 70 × 70 mm is normal: that is the board with its rails.

### Step 4: Upload the parts list and the placement file
- It should say **37 parts detected, 37 parts confirmed**: 37 lines, 77 parts on each board.
- The warning that J1, J2, TP1–TP15, H1–H6 and R26–R28 won't be assembled is expected.
- **L1 not in stock?** Search for C135263 (SXN SMNR4020-10UH) and use that. It fits the same pads, and the first run was built with it.
  Normal operation is the same; the coil in the list only adds margin during a short on the 5 V side.
- **Another part not in stock?** Take a replacement only if package, pinout and ratings are the same.

### Step 5: Check the placement
Compare JLCPCB's preview with these pictures. Click one to enlarge it.

| Top (unit side) | Bottom (DA-15 side) |
|---|---|
| [<img src="assembly/preview_top.svg" width="380" alt="Placement, unit side">](assembly/preview_top.svg) | [<img src="assembly/preview_bottom.svg" width="380" alt="Placement, DA-15 side">](assembly/preview_bottom.svg) |

Part shapes: JLCEDA/EasyEDA Official Library ([lceda.cn](https://lceda.cn/), [easyeda.com](https://easyeda.com)).

- **These 15 parts must be the right way round:** U1, U2, U3, U6, U7, U8, U9, Q1, Q2, D2, D4, D12, D14, D17 and D18.
  The pink dots in the pictures mark pin 1, or the stripe on D2, D12, D17 and D18. JLCPCB's preview must have its dots at the same pins.
  It also puts dots on other parts. Ignore those: these parts can sit either way round. The large dot between Q1 and U7 belongs to Q1.
- **Every leg must be on a pad.** If a part leaves one of its pads empty, it is turned the wrong way.
- **These stay empty:** R26, R27, R28, J1, J2 and the test pads.

If a part is wrong, check first that all three files are from the same version. If they are, turn the part in the preview.

### Step 6: Order, then approve
1. Check that both sides, the quantity and "Confirm Parts Placement" are still right, then order.
2. JLCPCB prepares the files and puts them in your order for approval. **Look there again:** it waits for you. Check the placement
   as in step 5, because JLCPCB may have changed something.

### Step 7: When the boards arrive
1. Try one in the printed frame. If an edge is rough where the rail was, sand it lightly.
2. Solder J1 and J2 and check the board with a multimeter before you connect power: [assembly guide](../docs/assembly.md).

**Another manufacturer?** The Gerbers and the parts list (LCSC numbers) can be used there too. The angles in the placement file are made for
JLCPCB's part library, so check every part in step 5 with extra care.

### If you export the placement file yourself

Only needed if you change the design. A CPL exported fresh from the EasyEDA project has the wrong angle for eight parts at JLCPCB.
The file in this folder is already corrected.

| Side | Part | Rotation in a fresh export → correct | Correct orientation (bottom parts seen from below) |
|---|---|---|---|
| Top | U2, U3 (TSSOP-16) | 0 → 270 | pin 1 top left, by the silk triangle |
| Top | D4 (BAT54S) | 0 → 180 | pin 1 by the triangle |
| Bottom | U8, U9 (SOT-753) | 180 → 0 | pin 1 bottom right, on the 3-leg side |
| Bottom | Q2 (BSS138) | 0 → 180 | pin 1 top left, next to the 5V pad |
| Bottom | U1 (AP63200) | 270 → 90 | pin 1 (FB) top right, by the triangle |
| Bottom | D17 (BZT52C4V7) | 0 → 180 | cathode on the right |

### Changes since the first run

The files were updated on 2026-12-30. JLCPCB had refused a later order because parts around D11 were less than 0.2 mm apart.
**If JLCPCB tells you the same, you have the old files:** download all three again.

- **Part positions:** eleven parts on the DA-15 side moved, and their tracks with them: F2 by 0.82 mm, D12 0.41 mm, D11 0.36 mm, and D15, D18, R23, R24,
  R25, R30, C23 and C24 by 0.05 to 0.22 mm. Test pad TP9 moved 0.14 mm. Fitted parts are now at least 0.3 mm apart, or 0.2 mm if both
  are at their largest size.
- **Silkscreen:** many labels moved next to their own part, and U6 now has one.
- **L1:** the list names the Sunlord WPN4020H100MT (C98364, 3.5 A saturation), the part the board was designed for. JLCPCB had none
  for the first run, which used the SXN SMNR4020-10UH (C135263, 1.6 A).

The circuit is unchanged. The pictures in this folder show the new layout; a board of the first run looks slightly different.

### Hand-soldered parts
How to solder them, and which side is which: [`docs/assembly.md`](../docs/assembly.md), section 3.

- **J1:** NorComp 172-015-213R011 (Digi-Key 37-172-015-213R011-ND). DA-15 female, vertical PCB mount, 4-40 screwlocks.
- **J2:** Sullins PRPC015DAAN-RC (Digi-Key 35-PRPC015DAAN-RC-ND). 2x15 male header, 2.54 mm. It mates with the Core2 / CoreS3 M-Bus. Pin 1 is the square pad.

### Optional parts (not fitted)
Where they are: [picture](#test-pads). R27 is on the unit side, R26 and R28 are on the DA-15 side.

- **R26 / R27** (10k 0603): tach pull-ups, left / right, from the tach line to the 12 V supply after the input diodes, for a tach
  source without its own pull-up. Fit them only when needed: with the unit's power off and the engine running, the tach line
  then feeds a little current into the board.
- **R28** (10k 0603): discrete alert output pull-up to the board's 5 V, for a logic input with no pull-up of its own. Leave it out when the output drives a warning light or relay.
- **R17** (0 Ω, fitted): lift it to test the eFuse on its own.

## Test pads

For bench checks and repairs. All 15 are on the DA-15 side; the board shows the short name, the schematic the TP number.

![Test pads and unpopulated parts, rev B](docs/test_pads_revB.png)

| On the board | Schematic | Signal |
|---|---|---|
| 5V | TP1 | 5 V to the unit, after the eFuse |
| 3V3 | TP2 | 3.3 V from the unit |
| GND | TP3 | Ground |
| VSNS | TP4 | Bus voltage sense, after the divider |
| DIM | TP5 | Dimmer input, after the divider (smaller pad than the others) |
| TL / TR | TP6 / TP7 | Tach left / right, output of the Schmitt trigger to the unit |
| TLA / TRA | TP8 / TP9 | Tach left / right, after the input divider |
| STAT | TP10 | Discrete alert output, DA-15 pin 1. Carries the supply of its load, e.g. 12 V |
| STRAP | TP11 | Read at start to tell rev B from rev A, then drives the discrete alert output (high = on) |
| RXL / TXL | TP12 / TP13 | RS-232 left, receive / transmit, 3.3 V side |
| RXR / TXR | TP14 / TP15 | RS-232 right, receive / transmit, 3.3 V side |

Connecting them to an oscilloscope's logic channels: [`tools/scope.md`](../tools/scope.md).

## DA-15 pinout (female, on the unit)

![DA-15 pinout, rev B](docs/da15_pinout_revB.png)

RX = the unit receives from the ignition, TX = the unit sends to the ignition.

| Pin | Signal | Core2 GPIO | CoreS3 GPIO | Rev A |
|---|---|---|---|---|
| 5 | +12 V aircraft, main | sensed on G35 | sensed on G10 | same |
| 11 | +12 V backup | – | – | new |
| 13 | Ground (power, RS-232, tach, status, dimmer share it) | GND | GND | same |
| 15 / 8 | RX / TX, left ignition | G13 / G14 | G18 / G17 | same |
| 6 / 14 | RX / TX, right ignition | G19 / G27 | G7 / G6 | same |
| 7 | Tach, left | G32 | G2 | same |
| 4 | Tach, right | G33 | G1 | same |
| 1 | Discrete alert output, switches to ground, up to 0.5 A | G26 | G9 | new |
| 2 | Dimmer input, 0–14 V DC, positive-side dimmers | G36 | G8 | new |
| 3, 9, 10, 12 | not connected | | | |

Pins 10 and 12 stay empty on purpose, so the backup input never sits next to pin 5 or pin 13.
The new pins (1, 2, 11) take bus voltage without damage, so a wiring mistake there doesn't harm the board.

The pins on the unit's side are in the [M-Bus pinout](docs/how_it_works.md#m-bus-pins-j2).

Other pins:
- **RS-232 transmit enable** (Core2 G25, CoreS3 G5; 10k pull-down). The transmitters stay off until the firmware drives it high.
- **Rule for the firmware:** keep the unit's own 5 V M-Bus output off, because this board feeds that bus.
- **CoreS3:** G1 / G2 are also the I2C pins of the red Grove port, and G8 / G9 the black Grove port (DIN base): leave both empty.

## Power input

| | |
|---|---|
| Inputs | Main (pin 5) and backup (pin 11), each with its own 1.1 A polyfuse, SMBJ18CA TVS and 60 V Schottky diode. The higher input carries the load; no gap when one drops. |
| Continuous input | 8–18 V to start (on point up to 7.95 V with tolerances); once running it stays on down to the switch-off point. Made for 12 V aircraft systems. |
| Switch-off | below ~6.5 V at the input (5.8–7.2 V with tolerances), back on above ~7.35 V: a clean off instead of a brownout |
| Above ~20 V | the TVS conducts and the polyfuse trips. **Not for 24/28 V systems.** |
| Reverse polarity | blocked by the input diodes (60 V) |
| 5 V output | 4.99 V (4.85–5.12 V) into M-Bus pin 28 through the eFuse; cut-off above 6.0 V, current limit ~1.86 A, no back-feed from the unit's USB |
| Board logic | runs from the Core2 / CoreS3 3.3 V rail |

The eFuse is rated 28 V on its input: it protects the unit from a failed buck converter on a
normal bus, not from a failed buck and a load dump at the same time.

## Measured (first board)

Compared with rev A in the [test report](docs/IGN-MC-adapter-revA-revB-report.pdf). All values are from boards of the first run: part
positions before 2026-12-30, and the other coil at L1 (see [Changes since the first run](#changes-since-the-first-run)).

| | Measured | Design |
|---|---|---|
| Switch-off / on, main input | 6.44 / 7.12 V | 5.8–7.2 / 6.9–8.0 V |
| Switch-off / on, backup input | 6.48 / 7.12 V | same |
| 5 V, no unit / CoreS3 at full load | 4.98 / 4.99 V | 4.85–5.12 V |
| Power, CoreS3 at full load, 9 / 12.5 / 14.4 V | 1.25 / 1.27 / 1.30 W | about as rev A (1.33–1.36 W) |
| Tach switching levels, on / off (CoreS3) | 4.15 / 2.98 V | 3.06–4.85 / 1.99–3.21 V |
| Tach switching current, on / off (Core2) | 71 / 50 µA | – |
| Tach input resistance | 57 kΩ | 57 kΩ |
| Discrete alert output while on, small LED load | 0.004 V | – |
| Converter noise on the 12 V input, 500 kHz | -53.1 dBV | rev A: -51.7 dBV |

- **Dips without a backup:** down to 7 V rides through; 6.5 V and below gives one clean restart, never stuck off.
- **Dips and pulled inputs with a backup:** no restart, also in 54 dips and with each input pulled during the 90 minutes.
- **USB and aircraft power together:** USB pulled four times, no restart; nothing fed back to the DA-15 side.
- **TD:** 46 of 46 bench checks on both units.
- **Radio noise, in the enclosure:** at the wires no more than rev A. Close to the converter coil (15 mm) 3 dB more in the
  COM band and 7 dB more at glideslope, VOR about equal.
- **Boards 1 to 4, automatic test:** off 6.48 / 6.51 / 6.60 / 6.60 V, on 7.23 / 7.14 / 7.32 / 7.26 V, 5 V at the CoreS3 4.96 / 4.93 / 4.97 / 4.93 V,
  21 of 21 checks each. Its voltage ramp is faster than the one by hand above, so the switch points read a little higher.
- **Reversed backup input:** 14.4 V the wrong way round on pin 11 with the main input at 14.4 V: no measurable current (0.1 mA), 5 V stays at 4.96 to 4.97 V.
- **Upper end of the input range:** 18.0 V for 20 s on pin 5 and on pin 11, one at a time, no unit, about 0.2 W load: 5 V stays at 4.97 to 4.98 V,
  input power 0.26 to 0.29 W from 12.5 to 18 V. Above 18 V not tested.
- **Not tested:** over-voltage trip of the eFuse (only its divider was measured: 1.002 V at the tap, which sets the trip to about 6 V), discrete alert output into a short, hot-plug overshoot.

## EasyEDA project

`source/IGN-MC adapter PCBA rev B/` is an EasyEDA Pro folder project (`.eprj3`). Open
`IGN-MC adapter PCBA rev B.eprj3` in the EasyEDA Pro desktop client (version 4.1 or newer).
The client keeps the folder and the editor in sync both ways: saving in the editor rewrites
the files in this folder.

DRC findings that are expected and need no action:
- **PCB, 6 clearance errors:** "Device to Prohibited Region" for the mounting holes H1–H6, as on rev A.
- **PCB, 1 netlist error** ("PCB and schematic netlist does not match", rule Import Changes): the connections are the same. EasyEDA also
  counts differences in part properties.

All connections in the schematic and on the PCB match. Still, check what "Update PCB from Schematic" would
change before applying it.

## Firmware

The firmware for the Core2 and CoreS3 is in the same IGN-MC repository (`src/`, `lib/`;
PlatformIO, M5Unified). It finds out by itself whether the board is rev A or rev B, and the
web page's header names it. Firmware from before rev B runs on this board too, but without the
discrete alert output (it stays off) and the dimmer input. The backup input needs no firmware.
