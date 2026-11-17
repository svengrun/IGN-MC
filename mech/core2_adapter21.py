# SPDX-FileCopyrightText: 2026 Sven Gruenitz
# SPDX-License-Identifier: GPL-3.0-or-later
"""Rev 21 (= rev 20 with a 1.0 mm fillet on the frame's outer top edge, as the user drew it in Shapr3D;
    the fillet needs the fused solid, so it is only in the _print files, made by union_step.py).
Rev 20 (= rev 19 with the panel insert holes enlarged from d4.0 to d4.5 for the press nuts).
Rev 19 (= rev 18 without the H11L1 opto pockets; 5.2 mm parts space behind the board is enough).
Rev 18 (= rev 17 with the DA-15 measured on the real part: PCB to flange underside 5.0 mm (was a 3.75 estimate),
    flange 1.0 mm, and the jackpost rivets stick 0.35 mm out of the flange front, so the back plate gets a relief there).
Rev 17 (= rev 16 with the 62 mm base wall raised to the Core2 face; the 54 mm frame step is gone).
Rev 16 (= rev 15 with the Core2 resting on the PCB, and opto pockets moved to the routed PCBA rev A).
  * Measured on the real Core2: the M-Bus engages well when the PCB front touches the Core2 frame, so the
    board front plane is the Core2 face (DEPTH = 0). PCB 1.6 mm, board position behind it unchanged.
  * H11L1 optos U4/U5 sit at y = +/-10.5 on the routed board (rev 15 assumed +/-9.0).
  * DA-15 female vertical PCB (NorComp 172-015-213R011): flange clamped against a 1.2 mm plate that is flush with
    the back face (no recessed window, so a hooded harness plug seats fully); working estimate PCB-to-flange 3.75 mm
  * 4.0 mm parts space behind the board; tabs, posts and panel inserts as rev 12
Front view: +X right, +Y up, +Z toward pilot. Z = 0 = panel front face = adapter back face.
"""
import math
from stepgen import rrect, circle, poly, write, hexagon, reverse

# ---------------- proto-derived ----------------
OUT = 54.0; OUT_R = 5.0
POCKET = 50.4; POCKET_CH = 2.12
BOARD = 50.0; BOARD_CH = 2.0
STACK = 22.0
TAB_X, TAB_Y = 18.0, 22.0
HDR_X = 19.05

# ---------------- chosen parts ----------------
HDR_INS, HDR_MATE = 2.50, 5.84    # Sullins PRPC015DAAN-RC: insulator 2.50, mating 5.84, tail 3.05, overall 11.39 mm
DSUB_BODY = 5.0                   # DA-15 PCB seating plane to flange underside (measured)
DSUB_FLANGE = 1.0                 # measured
DSUB_RIVET = 0.35                 # jackpost rivet head d4.5, protrudes 0.35 from the flange front (measured)
PLATE = 1.2                       # back plate under the DA-15 flange

# ---------------- stack ----------------
BACK = 2.0                                           # back wall elsewhere
Z_FL0 = PLATE                                        # 1.2 flange mating face
Z_FL1 = Z_FL0 + DSUB_FLANGE                          # 2.2
Z_BOARD0 = round(Z_FL1 + DSUB_BODY, 2)               # 7.2 board back
Z_BOARD1 = Z_BOARD0 + 1.6                            # 8.8
DEPTH = 0.0                                          # measured: PCB front touches the Core2 frame
H = Z_BOARD1 + DEPTH                                 # 8.8 Core2 face
TIPS = Z_BOARD1 + HDR_INS + HDR_MATE                 # 17.14 header pin tips
BASE = 62.0; BASE_R = 4.0; Z_BASE1 = H              # rev 17: base wall runs up to the Core2 face
PANEL = 23.65
JY = 16.66
CB_D = 6.2

core_screws = [(-STACK, STACK), (STACK, -STACK)]
panel_posts = [(PANEL, PANEL), (-PANEL, -PANEL)]

def chamfer_sq(half, ch, ccw=True):
    h, c = half, ch
    return poly([(-h + c, -h), (h - c, -h), (h, -h + c), (h, h - c), (h - c, h), (-h + c, h), (-h, h - c), (-h, -h + c)], ccw)

def tab(xc, side):
    y0, y1 = 20.0, 25.7
    x0, x1 = xc - 1.8, xc + 1.8
    if side > 0:
        pts = [(x0, y0 + 0.4), (x0 + 0.4, y0), (x1 - 0.4, y0), (x1, y0 + 0.4), (x1, y1), (x0, y1)]
    else:
        pts = [(x0, -y1), (x1, -y1), (x1, -y0 - 0.4), (x1 - 0.4, -y0), (x0 + 0.4, -y0), (x0, -y0 - 0.4)]
    return poly(pts), [circle(xc, side * TAB_Y, 0.75, False)]

dcut = poly([(-5.4, 13.7), (5.4, 12.2), (5.4, -12.2), (-5.4, -13.7)])     # clockwise -> hole; >=1 mm around the plug shell
flange_pocket = rrect(13.3, 39.9, 1.0, ccw=False)                         # flange 12.5 x 39.15 + 0.4 clearance
TOP_FILLET = 1.0                                     # rev 21: outer top edge of the frame (print files only)
INSERT_R = 2.25                                      # d4.5 panel press-nut holes (rev 19: d4.0)

def notched_pocket():
    """PCB pocket with the insert holes (r2.25 at (+,+) and (-,-)) cut into its chamfered corners.
    The holes reach past the chamfer, so without the notch the wall blocked part of them."""
    h, c, a = POCKET / 2, POCKET_CH, PANEL
    e = h - a                                            # 1.55 from insert centre to the pocket edge
    t = math.sqrt(INSERT_R ** 2 - e * e)                 # 1.631 half-chord on that edge
    segs = [('L', (-a + t, -h), (h - c, -h)), ('L', (h - c, -h), (h, -h + c)), ('L', (h, -h + c), (h, a - t)),
            ('A', (a, a), INSERT_R, (h, a - t), (a - t, h), True),
            ('L', (a - t, h), (-h + c, h)), ('L', (-h + c, h), (-h, h - c)), ('L', (-h, h - c), (-h, -a + t)),
            ('A', (-a, -a), INSERT_R, (-h, -a + t), (-a + t, -h), True)]
    return reverse(segs)                                 # clockwise = hole

pocket = notched_pocket
jack = [circle(0, JY, 1.65, False), circle(0, -JY, 1.65, False)]           # 4-40 jackpost studs, d3.3 clearance
cbores = [circle(x, y, CB_D / 2, False) for x, y in core_screws]
inserts = [circle(x, y, INSERT_R, False) for x, y in panel_posts]

part = []
POCKET_FLOOR = 0.8                                                   # plate split: rivet relief is the top 0.4 mm
rivet_relief = [circle(0, JY, 2.5, False), circle(0, -JY, 2.5, False)]     # d5.0 x 0.4 (PLATE - POCKET_FLOOR) over the d4.5 x 0.35 jackpost rivets
part.append(("Back plate lower", rrect(BASE, BASE, BASE_R), [dcut] + jack + cbores + inserts, 0.0, POCKET_FLOOR, 'print'))
part.append(("Back plate upper", rrect(BASE, BASE, BASE_R), [dcut] + rivet_relief + cbores + inserts, POCKET_FLOOR, PLATE, 'print'))
part.append(("Back wall upper", rrect(BASE, BASE, BASE_R), [flange_pocket] + cbores + inserts, PLATE, BACK, 'print'))
part.append(("Base wall", rrect(BASE, BASE, BASE_R), [pocket()], BACK, Z_BASE1, 'print'))
for i, (xc, side) in enumerate([(-TAB_X, 1), (TAB_X, 1), (-TAB_X, -1), (TAB_X, -1)]):
    o, h = tab(xc, side)
    part.append((f"Board tab {i+1}", o, h, BACK, Z_BOARD0, 'print'))
for i, (x, y) in enumerate(core_screws):
    part.append((f"Corner post Core2 screw {i+1}", circle(x, y, 3.4), [circle(x, y, 1.7, False)], BACK, Z_BOARD0, 'print'))
for i, (x, y) in enumerate(panel_posts):
    part.append((f"Corner post insert {i+1}", circle(x, y, 3.4), [circle(x, y, INSERT_R, False)], BACK, Z_BOARD0 - 0.6, 'print'))
    part.append((f"Corner post insert cap {i+1}", circle(x, y, 3.4), [], Z_BOARD0 - 0.6, Z_BOARD0, 'print'))

refs = []
refs.append(("REF PCBA 50x50", chamfer_sq(BOARD / 2, BOARD_CH),
             [circle(x, y, 1.6, False) for x in (STACK, -STACK) for y in (STACK, -STACK)]
             + [circle(x, y, 1.1, False) for x in (TAB_X, -TAB_X) for y in (TAB_Y, -TAB_Y)], Z_BOARD0, Z_BOARD1, 'ref'))
refs.append(("REF PCBA M-Bus header insulator 2.5mm", poly([(HDR_X - 2.54, -19.05), (HDR_X + 2.54, -19.05), (HDR_X + 2.54, 19.05), (HDR_X - 2.54, 19.05)]),
             [], Z_BOARD1, Z_BOARD1 + HDR_INS, 'ref'))
refs.append(("REF PCBA M-Bus header pin field", poly([(HDR_X - 1.59, -18.1), (HDR_X + 1.59, -18.1), (HDR_X + 1.59, 18.1), (HDR_X - 1.59, 18.1)]),
             [], Z_BOARD1 + HDR_INS, TIPS, 'ref'))
refs.append(("REF DA-15 flange", poly([(-6.25, -19.575), (6.25, -19.575), (6.25, 19.575), (-6.25, 19.575)]), jack, Z_FL0, Z_FL1, 'ref'))
refs.append(("REF DA-15 insulator body (estimate)", rrect(10.0, 27.7, 1.0), [], Z_FL1, Z_BOARD0, 'ref'))
refs.append(("REF DA-15 shell", poly([(-4.0, -12.3), (4.0, -10.8), (4.0, 10.8), (-4.0, 12.3)]), [], Z_FL0 - 6.0, Z_FL0, 'ref'))
for i, y in enumerate([JY, -JY]):
    refs.append((f"REF DA-15 clinch nut {i+1}", hexagon(0, y, 4.76), [circle(0, y, 1.4, False)], Z_FL1, Z_FL1 + 2.5, 'ref'))
    refs.append((f"REF 4-40 jackpost hex {i+1}", hexagon(0, y, 4.76), [circle(0, y, 1.3, False)], -4.8, 0.0, 'ref'))
refs.append(("REF panel 3mm", rrect(110, 100, 4),
             [circle(0, 0, 29, False)] + [circle(x, y, 1.75, False) for x in (PANEL, -PANEL) for y in (PANEL, -PANEL)], -3, 0, 'ref'))
refs.append(("REF Core2 back rim", rrect(54, 54, 6), [rrect(53, 53, 4.2, ccw=False)], H, H + 1, 'ref'))
refs.append(("REF Core2 body", rrect(54, 54, 6), [], H + 1, H + 14, 'ref'))

if __name__ == '__main__':
    print(f"H={H} board {Z_BOARD0}..{Z_BOARD1} depth {DEPTH} flange {Z_FL0}..{Z_FL1} header ins top {Z_BOARD1+HDR_INS} (face {H}) tips {TIPS} = face+{TIPS-H:.2f}")
    print(f"Core2 screw grip (head seat z={BACK} to Core2 face): {H-BACK:.2f} mm")
    print(f"parts space behind board: {Z_BOARD0-BACK} mm (back wall top {BACK})")
    write('Core2_Panel_Adapter_rev21.step', part, 'Core2 panel adapter rev 21')
    write('Core2_Panel_Adapter_rev21_references.step', refs, 'Core2 panel adapter rev 21 references')
    from union_step import print_files                  # one fused solid for the slicer: _print.step / .stl
    print_files('Core2_Panel_Adapter_rev21.step', top_fillet=TOP_FILLET)
