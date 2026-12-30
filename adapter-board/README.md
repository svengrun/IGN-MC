# IGN-MC adapter board PCBA, rev A

An adapter board that plugs into the M-Bus of an M5Stack Core2 or CoreS3 and connects it
to two Emagair E-Mag / P-Mag ignitions through one DA-15 connector:

- two RS-232 ports (TI TRS3221E, not isolated, shared ground)
- two tach inputs (H11L1 optocouplers)
- a 5 V buck converter (AP63200) that powers the Core2 / CoreS3 from the aircraft bus
- a bus-voltage sense line for the Core2 / CoreS3

These files are the ones used for the first production run (JLCPCB, Oct 2026).

**CoreS3:** the same board works on an M5Stack CoreS3, CoreS3 Lite and CoreS3 SE, which have the
same M-Bus layout. The signals sit at the same M-Bus positions, so they reach other GPIOs;
the firmware (`cores3` build) uses the right ones (table below). Tested on a CoreS3 on
2026-11-24: 5 V supply on aircraft power, bus-voltage sense, both RS-232 ports and both
tach inputs; the same on a CoreS3 SE on the bench on 2026-12-11.

## Board

| | |
|---|---|
| Size | 50 x 50 mm, 2 mm corner chamfers |
| Layers | 2 |
| Thickness | 1.6 mm |
| Material | FR-4, TG135 |
| Copper | 1 oz outer |
| Finish | HASL (with lead) |
| Colour | green mask, white silkscreen (ink-jet) |
| Vias | 0.3 mm hole, epoxy filled and capped |
| Holes | 4 x M2 (mounting tabs), 2 x M3 (Core2 screws) |
| Assembly | SMT on both sides |
| Hand soldered | J1 (DA-15), J2 (M-Bus header) |

## Folder contents

| Folder | File | Use |
|---|---|---|
| `fabrication/` | `Core2_adapter_revA_gerber.zip` | Gerbers and drill files (EasyEDA Pro 3.2.209). Upload as is to JLCPCB or another fab. |
| `assembly/` | `Core2_adapter_revA_BOM.csv` | Parts list with LCSC numbers (Digi-Key for J1). The `Assembly` column says what is SMT-placed and what is hand soldered. |
| `assembly/` | `Core2_adapter_revA_CPL.csv` | Pick-and-place: positions in mil, origin at the board centre, layer T/B. |
| `assembly/` | `preview_top.png`, `preview_bottom.png` | JLCPCB placement previews from the real order. Use them to check part rotations. |
| `schematic/` | `Core2_adapter_revA_schematic.pdf` | Schematic, one A3 page, redrawn 2026-11-21 for readability (same circuit and netlist), with design notes (power path, sense divider, RS-232 defaults, tach input, mechanical fit). |
| `source/` | `Core2_adapter_PCBA_revA.epro2` | EasyEDA Pro project "IGN-MC adapter PCBA rev A", exported 2026-11-21 (schematic redrawn; circuit and layout unchanged). Open it with File > Open > EasyEDA Pro project. Gerbers exported from it match the ordered set: same holes and the same geometry on every layer (checked within 0.02 mm); BOM and CPL list the same parts and positions. Before using "Update PCB from Schematic", see [DRC: expected findings](#drc-expected-findings). |
| `3d/` | `Core2_adapter_revA_board.step` | Bare board (outline, holes, copper) for enclosure design. The project has no 3D models for the parts. |

## Enclosure

The 3D-printable panel adapter that holds the Core2 and this board is in
`mech/` at the top of the repository: `Core2_Panel_Adapter_rev21_print.step`
/ `.stl` to print (one fused solid), `Core2_Panel_Adapter_rev21.step` with the
separate bodies, `..._references.step` with the Core2, board and DA-15 as
reference bodies only (don't print it), and `core2_adapter21.py` /
`stepgen.py` / `union_step.py`, which generate them.

## Ordering (JLCPCB)

1. Upload the Gerber zip. The first run used these settings:
   - Board: 2 layers, FR-4 TG135, 1.6 mm, 1 oz.
   - Finish and colour: HASL with lead, green mask, white silkscreen.
   - Vias: epoxy filled and capped.
   - Tests: flying-probe test and 4-wire Kelvin test.
   - Marking: "Remove Mark", so no order number is printed on the board.
   - Size: the board was ordered as 70 x 70 mm. JLCPCB added 10 mm edge rails so the 50 x 50 mm board can be assembled. The placement previews show the rails.
2. Turn on PCB Assembly for **both sides**, then upload the BOM and CPL.
   The first run used these assembly settings:
   - Standard PCBA, panel 1 x 1.
   - Edge rails and fiducials added by JLCPCB; boards depanelled and rails removed before delivery.
   - High-temperature solder paste, standard stencil.
   - Parts placement confirmed before production.
   - No baking, board cleaning, conformal coating, photo confirmation, assembly flying-probe test or function test.
   - "Complete file, just proceed with my own files".
3. Leave out J1 and J2 when the parts are matched. Solder them by hand afterwards.
4. Check the placement previews, especially D1–D10, U1–U5 and polarised parts.

### Hand-soldered parts
- **J1:** NorComp 172-015-213R011 (Digi-Key 37-172-015-213R011-ND). DA-15 female, vertical PCB mount, 4-40 screwlocks.
- **J2:** Sullins PRPC015DAAN-RC (Digi-Key 35-PRPC015DAAN-RC-ND). 2x15 male header, 2.54 mm. It mates with the Core2 M-Bus.

## DRC: expected findings

The EasyEDA project shows these DRC findings. They were already there on the
ordered board and need no action:

- **Schematic, 6 Info:** "Pad has no corresponding pin" for H1–H6. The mounting
  holes have a pad in the footprint but no pin in the symbol, because they
  carry no net.
- **Schematic, 2 Warnings:** "Component attributes does not match the Supplier
  Part", listing every part with a supplier number. The parts come from the
  KiCad import (`core2_adapter_*`), not from EasyEDA's library, so they never
  match its entry for that LCSC / Digi-Key number. Don't run "Device
  Standardization": it would replace symbols and footprints.
- **PCB, 6 Clearance errors:** "Device to Prohibited Region" for H1–H6. The
  holes sit inside their own keep-out areas; this is how the board was made.
- **PCB, 1 Netlist error:** "PCB and schematic netlist does not match" (rule
  Import Changes). The connections are identical; the difference is the net
  classes (GND, HV, PWR, V33, VIN) and their track-width rules, which exist only
  on the PCB, plus some part properties. Don't apply "Update PCB from
  Schematic" as offered: it would delete those classes and rules.

## DA-15 pinout (female, on the unit)

RX = the unit receives from the ignition, TX = the unit sends to the ignition.

| Pin | Signal | Core2 GPIO | CoreS3 GPIO |
|---|---|---|---|
| 5 | +12 V aircraft | sensed on G35 | sensed on G10 |
| 13 | Ground (power, RS-232 and tach share it) | GND | GND |
| 15 / 8 | RX / TX, left ignition | G13 / G14 | G18 / G17 |
| 6 / 14 | RX / TX, right ignition | G19 / G27 | G7 / G6 |
| 7 | Tach, left | G32 | G2 |
| 4 | Tach, right | G33 | G1 |
| 1–3, 9–12 | spare | | |

Other pins:
- **RS-232 transmit enable** (Core2 G25, CoreS3 G5; 10k pull-down). The transmitters stay off until the firmware drives it high.
- **Rule for the firmware:** keep the board's own 5 V M-Bus output off, because this board feeds that bus.
- **CoreS3:** G1 / G2 are also the I2C pins of its red Grove port: leave that port empty.

## Power input

| | |
|---|---|
| Continuous input | 7–18 V. Made for 12 V aircraft systems (9–16 V). |
| Below ~6.5 V | the 5 V output drops |
| Above ~20 V | the SMBJ18CA TVS (D1) conducts and F1 (1.1 A polyfuse) trips. **Not for 24/28 V systems.** |
| Reverse polarity | protected to −40 V (SS34) |
| Buck output | ~5.3 V. It reaches the M-Bus 5 V pin through a Schottky diode, about 4.9 V there. |
| Board logic | runs from the Core2 / CoreS3 3.3 V rail |

## Firmware

The firmware for the Core2 and CoreS3 is in the same IGN-MC repository (`src/`, `lib/`;
PlatformIO, M5Unified).
