---
title: "IGN-MC Assembly and Installation"
subtitle: "Building the unit from the frame, the adapter board (PCBA rev A) and an M5Stack Core2 v1.3 or CoreS3"
---

<!--
Kept as a separate document from manual.md (assembly and installation only).
Drawings: docs/img/asm_*.svg, made by tools/asm_drawings.py from the rev 21 frame and PCBA rev A dimensions
(run it again after changing it; it overwrites the asm_*.svg files).
-->

# 1. Before you start

> **Not certified for use in aircraft.** IGN-MC is an experimental project.
> It is not made, endorsed or supported by the maker of the ignitions.
> Use it at your own risk.

- Work on an anti-static mat or at least touch a grounded metal part before
  you handle the board or the Core2 / CoreS3.
- The lithium battery (if the unit has one) comes out in step 6. Don't bend,
  puncture or short it.
- The steps are written for the Core2; a CoreS3 goes together the same way,
  except step 6. The frame was made and checked with a Core2: the CoreS3 has
  the same outline, but check that it seats and the screws reach before you
  tighten them.
- Don't connect any power (aircraft or USB) until step 8 is done. The first
  power-up is on USB, to install the firmware (step 8a).

## 1.1 Parts

| Part | Qty | Notes |
|---|---|---|
| Printed frame | 1 | `mech/Core2_Panel_Adapter_rev21_print.stl` (one solid, ready to slice) |
| Adapter board, PCBA rev A | 1 | SMT parts fitted by the assembler; J1 and J2 not fitted |
| J1: DA-15 female, vertical PCB mount | 1 | NorComp 172-015-213R011 |
| 4-40 jackposts | 2 | Hold the DA-15 in the frame; the harness plug screws into them |
| J2: 2 × 15 pin header, 2.54 mm | 1 | Sullins PRPC015DAAN-RC |
| M5Stack Core2 v1.3, CoreS3, CoreS3 Lite or CoreS3 SE | 1 | Back plate or cover and battery (if any) removed (step 6) |
| Heat-set insert #6-32, L 1/4", D 5.4 mm | 2 | |
| Screw M1.7 × 5 | 4 | Board to frame (H1 to H4) |
| Screw M3 × 18 | 1 | Core2 / CoreS3, top-left corner (seen from the front) |
| Screw M3 × 22 | 1 | Core2 / CoreS3, bottom-right corner (seen from the front) |
| Threaded rod #6-32 × 3/4" | 2 | Into the inserts; they go through the panel |
| Serrated flange nut #6-32, 18-8 stainless | 2 | Behind the panel |
| Loctite 243 (medium strength, blue) | | Rods into the inserts |
| Grove port plug (optional) | 1 | There is a 3D printable plug to cover the unused Grove port on the side of the Core2 / CoreS3 on MakerWorld: [Grove Port Cap](https://makerworld.com/en/models/3002916-grove-port-cap-for-m5stack-stick-series). Not part of this project. |

## 1.2 Tools

- Soldering iron with a **heat-set insert tip** for #6-32 inserts, and a
  normal tip for the connectors. Solder and flux.
- Flush cutters.
- Isopropyl alcohol (IPA) and a small brush.
- Screwdrivers for M1.7 and M3 screws, a nut driver for the jackposts.

## 1.3 The steps

1. Heat-set the two inserts into the frame
2. Solder the 30-pin M-Bus header (J2)
3. Fit and solder the DA-15 (J1), with the frame as the jig
4. Trim the DA-15 pins, clean the board
5. Screw the board into the frame
6. Open the unit and take out the battery, if it has one
7. Put the Core2 / CoreS3 on the header
8. Screw the Core2 / CoreS3 to the frame, then install the firmware and check the unit (8a)
9. Threaded rods into the inserts, then into the panel

# 2. Frame

## Step 1: Heat-set the inserts

![](img/asm_1_inserts.svg)

1. Lay the frame on the bench with its **back face up** (the flat face that
   lies on the panel, with the D-shaped window).
2. Put an insert on the tip of the hot iron and press it into one of the two
   insert holes (top-left and bottom-right in the drawing). Push **straight
   down, slowly**, and let the heat do the work.
3. Stop when the insert is **flush with the back face**. Take the iron off
   and hold the frame still for a few seconds while the plastic sets.
4. Do the second insert the same way.

**Alignment is what matters here.** The inserts take the two threaded rods
that go through the panel's instrument mounting holes. An insert that goes
in at an angle makes its rod lean, and the unit won't fit the panel holes.

- Keep the iron square to the face the whole time. If you can, use a drill
  press or an insert press to guide the iron.
- An insert that stands out of the back face stops the frame from lying flat
  on the panel. Press it level with the face while the plastic is still soft.
- Don't push deeper than flush: only 0.6 mm of plastic closes the hole
  behind the insert.
- Check: screw a #6-32 screw or one of the rods into each insert (without
  Loctite). It must stand square to the face. Take it out again.

# 3. Adapter board

The board has parts on both sides. The side with the two large white
optocouplers (U4, U5) is the **bottom**: it faces the frame and the panel.
The M-Bus header goes on the other side, the **top**, where the Core2 / CoreS3 sits.

## Step 2: Solder the M-Bus header (J2)

![](img/asm_2_header.svg)

1. Put the header into its 30 holes from the **top** (the side without the
   optocouplers): **short pins** into the board, long pins pointing up.
2. The black plastic must lie **flat on the board** along its whole length,
   and the pins must be square to the board.
3. Solder one pin at each end, on the bottom (optocoupler) side.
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
2. Put the DA-15 into the frame: the metal shell goes down through the
   D-shaped window, and the flange lies in its pocket in the floor of the
   frame. **The D fits one way round only**: the wide side of the D goes
   where the drawing shows it. Don't force it.
3. Put the board on top, **optocouplers facing down**, so the 15 DA-15 pins
   come up through their holes in the board.
4. Press the board down. It must lie **flat in the frame**: on the four
   supports and on the DA-15, with no gap at any corner.
5. Turn the frame over carefully, holding the board in place, and screw the
   two **4-40 jackposts** in from the back, through the frame and the
   flange into the DA-15. Snug only: they clamp the connector square to the
   frame, which sets its position for soldering.
6. Turn the frame back over. Check once more that the board is flat.
7. Solder all 15 DA-15 pins from the top.
8. Take out the jackposts and lift the board with the DA-15 out of the
   frame.

## Step 4: Trim the DA-15 pins, clean the board

![](img/asm_4_trim_clean.svg)

1. Trim the DA-15 pins on the top side with flush cutters, close to the
   solder joints: no more than about 1 mm should stick out. The Core2 / CoreS3 sits
   directly on this side of the board.
2. Clean off the flux on **both** sides with isopropyl alcohol and a brush.
3. Let the board dry completely.
4. Look over every joint of J1 and J2: shiny, no bridges between pins, no
   solder balls.

## Step 5: Screw the board into the frame

![](img/asm_5_board_screws.svg)

1. Put the board back into the frame (DA-15 shell through the window, as in
   step 3) and press it down flat.
2. Screw the two 4-40 jackposts back in from the back, snug.
3. Screw four **M1.7 × 5** screws through holes **H1 to H4** into the frame.
   They thread into the plastic: turn gently and stop when snug, or the
   thread strips.
4. Leave **H5 and H6** empty: the Core2 / CoreS3 screws go through them in step 8.

# 4. Core2 or CoreS3

## Step 6: Open the unit, take out the battery

How the back comes off depends on the board. Do only the part for yours.

### Core2 and CoreS3 Lite

![](img/asm_6_core2_prep.svg)

1. Switch the unit off and unplug USB.
2. Remove the screws that hold the back plate and lift the back plate off.
3. Unplug the battery: pull the plug, not the wires. Take the battery out.
4. Put the back plate, its screws and the battery aside; they aren't used.
   Recycle the battery properly.

### CoreS3

Its battery sits in the base plate, so it comes off with it.

1. Switch the CoreS3 off and unplug USB.
2. Remove the screws of the base plate and take the base plate off. There is
   nothing to unplug inside.
3. Put the base plate and its screws aside; they aren't used.

### CoreS3 SE

<!-- TODO: check on a real CoreS3 SE (cover, screws, fit in the frame) -->
The CoreS3 SE has no battery: only the back plate comes off.

1. Unplug USB.
2. Remove the screws that hold the back plate and lift the back plate off.
3. Put the back plate and its screws aside; they aren't used.

IGN-MC is built to run without a battery: the unit runs only while it has
aircraft or USB power, and the firmware does not support a battery.

## Step 7: Put the Core2 / CoreS3 on the header

![](img/asm_7_core2_pins.svg)

**This is the step that matters most.** The 30 pins of the M-Bus header must
go into the 30 holes of the Core2's / CoreS3's socket, with none left over at either end
and no row offset.

1. Hold the Core2 / CoreS3 over the frame, screen up, with its socket over the
   header.
2. Look from two sides: both ends of the socket must be over the end pins,
   and both rows must line up.
3. Lower it **straight down**, press evenly until it sits on the
   board.
4. If it doesn't go on easily, lift it off and look again. Never force it:
   bent pins short against each other.

A Core2 / CoreS3 put on one pin or one row off connects the wrong pins, for example
the 5 V supply to a signal pin. It can damage the unit or the board as soon
as power is applied.

## Step 8: Screw the Core2 / CoreS3 to the frame

![](img/asm_8_core2_screws.svg)

The two M3 screws have **different lengths**:

| Corner, seen from the front (screen up; at the bottom: the Core2's red buttons or the CoreS3's red circle) | Screw |
|---|---|
| Top-left | **M3 × 18** |
| Bottom-right (near the red buttons / red circle) | **M3 × 22** |

1. Hold the Core2 / CoreS3 down on the frame and turn the unit over.
2. Put each screw in from the back, through the frame and the board (H5 /
   H6) into the Core2 / CoreS3. Seen from the back the corners are mirrored: the
   M3 × 22 is at the bottom-left and the M3 × 18 at the top-right.
3. Tighten gently, snug only.
4. The screw heads must sit fully in their recesses (6.2 mm wide, 2 mm
   deep): the back of the frame lies flat on the panel.

## Step 8a: Install the firmware and check the unit

A new Core2 or CoreS3 doesn't have the IGN-MC firmware yet. The first install has to
be done over USB from a computer; later updates can come from the SD card or
the web page. The computer used needs to have any python3 (3.7 or newer) installed.

1. Download the flasher zip for your board from the latest release on the
   repository's GitHub Releases page and unzip it: `IGN-MC-flasher-<version>.zip`
   for a Core2, `IGN-MC-flasher-cores3-<version>.zip` for a CoreS3. It holds the
   flasher and that release's firmware for the board.
2. Connect the unit to the computer with a USB-C cable (no aircraft power).
   The flasher refuses a zip for the other board and writes nothing.
3. In the unzipped folder, run `python3 flash_m5.py` (Windows:
   `py flash_m5.py`). The first run sets up what it needs (internet, about a
   minute). It must end with **OK**: the unit then runs the version in the
   zip. Python and USB drivers: see the README in the folder.
4. Check the unit on USB power: it starts, shows "Checking tach..." and
   then the Config page.

Don't install the unit in the panel until both checks pass.

# 5. Installing in the panel

## Step 9: Threaded rods and panel

![](img/asm_9_rods_panel.svg)

The unit fits a standard 2-1/4" instrument hole. The DA-15 goes through the
instrument hole, and the two threaded rods through two of the instrument's
four mounting holes (diagonally opposite).

1. Put one drop of **Loctite 243** on the end of each #6-32 × 3/4" rod.
2. Screw the rods into the inserts by hand until they stop. Don't force
   them: only a thin wall closes the insert holes, and a rod pushed hard
   against it can break it or push the insert out.
3. Let the Loctite cure before you load the rods (full strength after about
   24 hours).
4. Put the unit on the front of the panel: the rods through the mounting
   holes, the DA-15 through the instrument hole.
5. Behind the panel, put a #6-32 serrated flange nut on each rod and tighten
   it snug.
6. Plug in the harness and screw its plug to the jackposts. The pin-out is
   in the user manual (DA-15 connector).
