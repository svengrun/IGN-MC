---
title: "IGN-MC Assembly and Installation"
subtitle: "Building the unit from the frame, the adapter board (rev B or rev A) and an M5Stack Core2 v1.3 or CoreS3"
---

<!--
Kept as a separate document from manual.md (assembly and installation only).
Drawings: docs/img/asm_*.svg, made by tools/asm_drawings.py from the rev 21 frame and the dimensions of both boards
(run it again after changing it; it overwrites the asm_*.svg files).
-->

# 1. Before you start

> **WARNING: not certified for use in aircraft.** IGN-MC is an experimental project.
> It is not made, endorsed or supported by the maker of the ignitions.
> Use it at your own risk.

> **WARNING:** Don't bend, puncture or short the unit's lithium battery. It comes out in step 6, if
> the unit has one.

> **CAUTION:** Don't connect any power (aircraft or USB) until step 8 is done. The first power-up is
> on USB, to install the firmware (step 9).

> **CAUTION:** Work on an anti-static mat, or at least touch a grounded metal part before you handle
> the board or the Core2 / CoreS3.

- The Core2 and the CoreS3 both fit the frame and go together the same way, except
  step 6.
- **Rev B or rev A?** The name is printed on the board: "IGN-MC adapter rev B" or
  "PMag M5 Stack Core 2 adapter rev A". Outline, holes, connectors and steps are the
  same; what tells the two sides apart is not ([section 3](#3-adapter-board)).

## 1.1 Parts

| Part | Qty | Notes |
|--------------------|---|--------------------------|
| Printed frame | 1 | `mech/Core2_Panel_Adapter_rev21_print.stl` (one solid, ready to slice) |
| Adapter board, rev B or rev A | 1 | SMT parts fitted by the assembler; J1 and J2 not fitted |
| J1: DA-15 female, vertical PCB mount | 1 | NorComp 172-015-213R011 (Digi-Key 37-172-015-213R011-ND) |
| 4-40 jackposts | 2 | Hold the DA-15 in the frame; the harness plug screws into them |
| J2: 2 × 15 pin header, 2.54 mm | 1 | Sullins PRPC015DAAN-RC (Digi-Key 35-PRPC015DAAN-RC-ND) |
| M5Stack Core2 v1.3, CoreS3, CoreS3 Lite or CoreS3 SE | 1 | Back plate or cover and battery (if any) removed (step 6) |
| Heat-set insert #6-32, L 1/4", D 5.4 mm | 2 | |
| Screw M1.7 × 5 | 4 | Board to frame (H1 to H4) |
| Screw M3 × 18, flat head, hex drive, 18-8 stainless | 1 | Core2 / CoreS3, top-left corner (seen from the front). McMaster-Carr [92125A135](https://www.mcmaster.com/92125A135/) |
| Screw M3 × 22, flat head, hex drive, 18-8 stainless | 1 | Core2 / CoreS3, bottom-right corner (seen from the front). McMaster-Carr [92125A371](https://www.mcmaster.com/92125A371/) |
| Threaded rod #6-32 × 3/4", 18-8 stainless | 2 | Into the inserts; they go through the panel. McMaster-Carr [95412A872](https://www.mcmaster.com/95412A872/) |
| Serrated flange nut #6-32, 18-8 stainless | 2 | Behind the panel. McMaster-Carr [93776A370](https://www.mcmaster.com/93776A370/) |
| Loctite 243 (medium strength, blue) | | Rods into the inserts |
| Grove port plug (optional) | 1 | There is a 3D printable plug to cover the unused Grove port on the side of the Core2 / CoreS3 on MakerWorld: [Grove Port Cap](https://makerworld.com/en/models/3002916-grove-port-cap-for-m5stack-stick-series). Not part of this project. |

## 1.2 Tools

- Soldering iron with a **heat-set insert tip** for #6-32 inserts, and a
  normal tip for the connectors. Solder and flux.
- Flush cutters.
- Isopropyl alcohol (IPA) and a small brush.
- A screwdriver for the M1.7 screws, a 2 mm hex key for the M3 screws, a nut driver for the
  jackposts.
- A multimeter.
- A male DA-15 plug, to line up the pins while you solder (step 3). The harness plug will do.

# 2. Frame

## Step 1: Heat-set the inserts

![](img/asm_1_inserts.svg)

The **back face** is the flat face that lies on the panel, with the D-shaped window. The two
insert holes are top-left and bottom-right in the drawing.

1. Lay the frame on the bench with its **back face up**.
2. Put an insert on the tip of the hot iron.
3. Press it into one of the insert holes. Push **straight down, slowly**, and let the heat do
   the work.
4. Stop when the insert is **flush with the back face**.
5. Take the iron off and hold the frame still for a few seconds while the plastic sets.
6. Do the second insert the same way.

**Alignment is what matters here.** The inserts take the two threaded rods
that go through the panel's instrument mounting holes. An insert that goes
in at an angle makes its rod lean, and the unit won't fit the panel holes.

- Keep the iron square to the face. A drill press or an insert press helps.
- An insert that stands out keeps the frame off the panel: press it level while the
  plastic is soft. Don't go deeper than flush, only 0.6 mm of plastic closes the hole.
- Check: screw a rod into each insert (without Loctite). It must stand square to the
  face. Take it out again.

# 3. Adapter board

The board has parts on both sides, and each connector fits into its holes from either
side.

> **CAUTION:** Find out which side is which before you solder. With a connector on the wrong side the
> board can't be used until it is unsoldered again.

![](img/asm_0_sides.svg)

| | Unit side (M-Bus header J2) | Panel side (DA-15 J1) |
|----|------------|--------------|
| **Rev B** | "M-BUS HEADER THIS SIDE" and "DA-15 OTHER SIDE" | "DA-15 THIS SIDE", "M-BUS HEADER OTHER SIDE" and the board's name |
| **Rev A** | "J2" next to the header's outline | The two large optocouplers (U4, U5) and the board's name |

Rev B has no optocouplers, so go by the printing.

## Step 2: Solder the M-Bus header (J2)

![](img/asm_2_header.svg)

The **unit side** is marked "M-BUS HEADER THIS SIDE" on rev B. On rev A it is the side without the
optocouplers.

1. Put the header into its 30 holes from the unit side: **short pins** into the board, long
   pins pointing up.
2. Check that the black plastic lies **flat on the board** along its whole length. The pins must
   be square to the board.
3. Solder one pin at each end, on the panel side.
4. Check again: flat, square, no gap under the plastic. If not, reheat one
   pin and press the header down.
5. Solder the other 28 pins.

The long pins go into the Core2's / CoreS3's socket in step 7. A header that is lifted
or tilted keeps the Core2 / CoreS3 from seating, or bends its pins.

## Step 3: Fit and solder the DA-15 (J1)

![](img/asm_3_da15.svg)

The DA-15 is the most critical part to solder. It is soldered in the frame,
so the frame sets its height and position. Soldered any other way, the
connector may not line up with the frame and the board won't sit right.

1. Lay the frame on the bench with its open side up (back face down).
2. Turn the DA-15 so that the wide side of its D faces the wide side of the D-shaped window.
   **Check this well:** the connector also goes in the wrong way round, with hardly any force.
3. Put the DA-15 into the frame. The metal shell goes down through the window, and the flange lies
   in its pocket in the floor of the frame.
4. Put the board on top, **panel side down**, so the 15 DA-15 pins come up through their holes.
   On rev B, "DA-15 THIS SIDE" faces the frame; on rev A, the optocouplers do.
5. Check that the wide side of the D is on the side of the M-Bus header.
6. Press the board down. It must lie **flat in the frame**, on the four supports and on the DA-15.
   There must be no gap at any corner.
7. Hold the board in place and turn the frame over carefully.
8. Screw the two **4-40 jackposts** in from the back, through the frame and the flange into the
   DA-15. Snug only: they clamp the connector square to the frame, which sets its position for
   soldering.
9. **Plug a male DA-15 all the way into the connector.** It holds the contacts in line while you
   solder.
10. Turn the frame back over and rest it on two blocks, so that it doesn't stand on the plug.
11. Check once more that the board is flat.
12. Solder all 15 DA-15 pins from the unit side.
13. Leave the plug in until the joints are cold, then take it out.
14. Take out the jackposts.
15. Lift the board with the DA-15 out of the frame.

**Why the plug?** The contacts have some play in the connector. Without the plug they can set out of
line, and the harness plug then goes in badly.

## Step 4: Trim the DA-15 pins, clean and check the board

![](img/asm_4_trim_clean.svg)

1. Trim the DA-15 pins on the unit side with flush cutters, close to the
   solder joints. No more than about 1 mm should stick out: the Core2 / CoreS3 sits
   directly on this side.
2. Clean off the flux on **both** sides with isopropyl alcohol and a brush.
3. Let the board dry completely.
4. Look over every joint of J1 and J2: shiny, no bridges between pins, no
   solder balls.

![](img/asm_4_meter.svg)

> **CAUTION:** Don't fit the unit or connect power before the board has passed this check. A solder
> bridge next to the 5 V pin can damage the unit.

**Then check with a multimeter on continuity:**

| Measure | Must |
|----------------------------|--------|
| DA-15 pin 13 to M-Bus 1, 3 and 5 | beep: ground |
| DA-15 pin 5 (+12 V) to pin 13, and to the pins next to it | not beep |
| Rev B: DA-15 pin 11 (backup) to pin 13, and to the pins next to it | not beep |
| M-Bus 28 (5 V) to 26, 27, 29, 30 and to ground | not beep |
| M-Bus 12 (3.3 V) to 10, 11, 13, 14 and to ground | not beep |

A short beep that stops at once is a capacitor charging. If it keeps beeping, find the
bridge before you go on.

## Step 5: Screw the board into the frame

![](img/asm_5_board_screws.svg)

1. Put the board back into the frame as in step 3, with the DA-15 shell through the window.
   Press it down flat.
2. Screw the two 4-40 jackposts back in from the back, snug.
3. Screw four **M1.7 × 5** screws through holes **H1 to H4** into the frame.
   They thread into the plastic: turn gently and stop when snug, or the
   thread strips.
4. Leave **H5 and H6** empty: the Core2 / CoreS3 screws go through them in step 8.

# 4. Core2 or CoreS3

## Step 6: Open the unit, take out the battery

How the back comes off depends on the board. Do only the part for yours.

> **WARNING:** Don't bend, puncture or short the lithium battery.

### Core2 and CoreS3 Lite

![](img/asm_6_core2_prep.svg)

1. Switch the unit off and unplug USB.
2. Remove the screws that hold the back plate and lift the back plate off.
3. Unplug the battery: pull the plug, not the wires.
4. Take the battery out and recycle it properly.
5. Put the back plate and its screws aside; they aren't used.

### CoreS3

Its battery sits in the base plate, so it comes off with it.

1. Switch the CoreS3 off and unplug USB.
2. Remove the screws of the base plate and take the base plate off. There is
   nothing to unplug inside.
3. Put the base plate and its screws aside; they aren't used.

### CoreS3 SE

The CoreS3 SE has no battery: only the back plate comes off.

1. Unplug USB.
2. Remove the screws that hold the back plate and lift the back plate off.
3. Put the back plate and its screws aside; they aren't used.

### All units

IGN-MC is built to run without a battery, and the firmware does not support one. The unit runs only
while it has aircraft or USB power.

## Step 7: Put the Core2 / CoreS3 on the header

![](img/asm_7_core2_pins.svg)

**This is the step that matters most.** The 30 pins of the M-Bus header must
go into the 30 holes of the Core2's / CoreS3's socket. No pin may be left over at either end,
and the rows must not be offset.

> **CAUTION:** Never force the unit onto the header: bent pins short against each other. One pin or one
> row off connects the wrong pins, for example the 5 V supply to a signal pin. That can damage the unit
> or the board as soon as power is applied.

1. Hold the Core2 / CoreS3 over the frame, screen up, with its socket over the
   header.
2. Look from two sides. Both ends of the socket must be over the end pins,
   and both rows must line up.
3. Lower it **straight down** and press evenly until it sits on the board.
4. If it doesn't go on easily, lift it off and look again.

## Step 8: Screw the Core2 / CoreS3 to the frame

![](img/asm_8_core2_screws.svg)

The two M3 screws have **different lengths**:

| Corner, seen from the front (screen up; below it: the Core2's red buttons, or the CoreS3's camera with the red circle around it) | Screw |
|----------------------------|--------|
| Top-left | **M3 × 18** |
| Bottom-right | **M3 × 22** |

Seen from the back the corners are mirrored: the M3 × 22 is at the bottom-left and the M3 × 18 at
the top-right.

1. Hold the Core2 / CoreS3 down on the frame and turn the unit over.
2. Put each screw in from the back, through the frame and the board (H5 /
   H6), into the Core2 / CoreS3.
3. Tighten gently, snug only.
4. Check that the screw heads sit fully in their recesses (6.2 mm wide, 2 mm deep). The back of the
   frame must lie flat on the panel.

## Step 9: Install the firmware and check the unit

A new Core2 or CoreS3 doesn't have the IGN-MC firmware yet. The first install has to
be done over USB from a computer; later updates can come from the SD card or
the web page. The computer used needs to have any python3 (3.7 or newer) installed.

The flasher zip holds the flasher and that release's firmware for the board:

- **Core2:** `IGN-MC-flasher-<version>.zip`
- **CoreS3:** `IGN-MC-flasher-cores3-<version>.zip`

> **CAUTION:** Don't install the unit in the panel until the checks in these steps pass.

1. Download the flasher zip for your board from the latest release on the
   repository's GitHub Releases page.
2. Unzip it.
3. Connect the unit to the computer with a USB-C cable (no aircraft power).
4. In the unzipped folder, run `python3 flash_m5.py` (Windows:
   `py flash_m5.py`). It must end with **OK**: the unit then runs the version in the zip.
5. Check the unit on USB power: it starts, shows "Checking tach..." and
   then the Config page.
6. **Rev B:** open the unit's web page (user manual, section 7.1). Its header must say
   **Adapter rev B**.

**About the flasher:** the first run sets up what it needs (internet, about a minute). It refuses a
zip for the other board and writes nothing. Python and USB drivers: see the README in the folder.

**If the header of a rev B unit says rev A,** look at the M-Bus header's solder
joints and at how the unit sits on it. If it names no board, the firmware is too old for rev B's
discrete alert output and lighting bus input.

### Optional, rev B: automatic board test

If you have an electronics bench, `tools/revb_board.py` in the repository tests the board
through its DA-15 in about 1.5 minutes. It covers the power inputs, 5 V, serial ports, tach inputs,
discrete alert output, lighting bus and the switch-off voltage. It ends with PASS or FAIL and names
what failed.

It needs two power supplies (one with two channels), a two-channel signal generator, an
oscilloscope and two USB to RS-232 adapters. It is written for certain models. Equipment,
wiring and use are in `tools/revb_board.md`. Without a bench, the multimeter check in step 4
and the checks above have to do.

# 5. Installing in the panel

## Step 10: Threaded rods and panel

![](img/asm_10_rods_panel.svg)

The unit fits a standard 2-1/4" instrument hole. The DA-15 goes through the
instrument hole, and the two threaded rods through two of the instrument's
four mounting holes (diagonally opposite).

> **CAUTION:** Don't force the rods into the inserts. Only a thin wall closes the insert holes. A rod
> pushed hard against it can break it or push the insert out.

1. Put one drop of **Loctite 243** on the end of each #6-32 × 3/4" rod.
2. Screw the rods into the inserts by hand until they stop.
3. Let the Loctite cure before you load the rods (full strength after about
   24 hours).
4. Put the unit on the front of the panel. The rods go through the mounting
   holes, the DA-15 through the instrument hole.
5. Behind the panel, put a #6-32 serrated flange nut on each rod and tighten
   it snug.
6. Plug in the harness.
7. Screw its plug to the jackposts.

**Next, in the user manual:** the quick start (section 2), and the wiring with its fuses and
ground rule (3.4). On the first engine run, check for swapped left and right wires (3.7).
