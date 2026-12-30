#!/usr/bin/env python3
# SPDX-FileCopyrightText: 2026 Sven Gruenitz
# SPDX-License-Identifier: GPL-3.0-or-later
"""Assembly manual drawings: tools/asm_drawings.py [out_dir]  (default docs/img).
Drawings for the assembly manual (docs/img/asm_*.svg), to scale from the rev 21 frame and the adapter boards
rev A and rev B (same outline, holes and connector positions).
Front view: +X right, +Y up (Core2 screen top), Z toward the pilot. Back view mirrors X."""
import math, os, sys

OUT = sys.argv[1] if len(sys.argv) > 1 else os.path.join(os.path.dirname(os.path.abspath(__file__)), "..", "docs", "img")
C = dict(frame='#dfe4ea', frame_s='#4d5966', far='#eef1f4', pcb='#2f7d4a', pcb_s='#1c4f2e', brass='#d6a929',
         brass_s='#8a6a10', steel='#bcc3ca', steel_s='#59616a', blk='#2a2a2a', gold='#d9b23a', white='#fbfbf7',
         red='#c0392b', green='#2e8b57', blue='#1f6fb4', loc='#2f6fd6', txt='#222', note='#555', core='#2b2b2b',
         orange='#e67e22')


def esc(s):
    return s.replace('&', '&amp;').replace('<', '&lt;').replace('>', '&gt;')


class D:
    def __init__(s, w, h, title, sub=None):
        s.w, s.h, s.e = w, h, []
        s.text(w / 2, 28, title, 17, 'middle', 'bold')
        if sub:
            s.text(w / 2, 48, sub, 12, 'middle', fill=C['note'])

    def add(s, x):
        s.e.append(x)

    def rect(s, x, y, w, h, fill, stroke='#333', sw=1.2, rx=0, extra=''):
        if w < 0: x, w = x + w, -w
        if h < 0: y, h = y + h, -h
        s.add(f'<rect x="{x:.1f}" y="{y:.1f}" width="{w:.1f}" height="{h:.1f}" rx="{rx:.1f}" fill="{fill}" '
              f'stroke="{stroke}" stroke-width="{sw}" {extra}/>')

    def poly(s, pts, fill, stroke='#333', sw=1.2, extra=''):
        p = ' '.join(f'{x:.1f},{y:.1f}' for x, y in pts)
        s.add(f'<polygon points="{p}" fill="{fill}" stroke="{stroke}" stroke-width="{sw}" stroke-linejoin="round" {extra}/>')

    def line(s, x1, y1, x2, y2, stroke='#333', sw=1.5, arrow=None, dash=None, extra=''):
        a = ''
        if arrow:
            m = {'#c0392b': 'red', '#1f6fb4': 'blue', '#2e8b57': 'green'}.get(stroke, 'dark')
            if arrow in ('end', 'both'): a += f' marker-end="url(#ar-{m})"'
            if arrow in ('start', 'both'): a += f' marker-start="url(#ar-{m})"'
        dd = f' stroke-dasharray="{dash}"' if dash else ''
        s.add(f'<line x1="{x1:.1f}" y1="{y1:.1f}" x2="{x2:.1f}" y2="{y2:.1f}" stroke="{stroke}" stroke-width="{sw}"'
              f' stroke-linecap="round"{a}{dd} {extra}/>')

    def path(s, d, fill='none', stroke='#333', sw=1.5, extra=''):
        s.add(f'<path d="{d}" fill="{fill}" stroke="{stroke}" stroke-width="{sw}" stroke-linejoin="round" {extra}/>')

    def circ(s, cx, cy, r, fill, stroke='#333', sw=1.2, extra=''):
        s.add(f'<circle cx="{cx:.1f}" cy="{cy:.1f}" r="{r:.1f}" fill="{fill}" stroke="{stroke}" stroke-width="{sw}" {extra}/>')

    def text(s, x, y, t, size=12, anchor='start', weight='normal', fill=None, lh=None, extra=''):
        fill = fill or C['txt']
        lines = t if isinstance(t, list) else [t]
        lh = lh or size * 1.3
        spans = ''.join(f'<tspan x="{x:.1f}" dy="{0 if i == 0 else lh:.1f}">{esc(l)}</tspan>' for i, l in enumerate(lines))
        s.add(f'<text x="{x:.1f}" y="{y:.1f}" font-size="{size}" text-anchor="{anchor}" font-weight="{weight}" '
              f'fill="{fill}" {extra}>{spans}</text>')

    def ok(s, x, y, r=11):
        s.circ(x, y, r, C['green'], 'none', 0)
        s.path(f'M{x - r * .45:.1f},{y:.1f} L{x - r * .1:.1f},{y + r * .38:.1f} L{x + r * .5:.1f},{y - r * .38:.1f}',
               stroke='#fff', sw=2.4)

    def bad(s, x, y, r=11):
        s.circ(x, y, r, C['red'], 'none', 0)
        k = r * .4
        s.path(f'M{x - k:.1f},{y - k:.1f} L{x + k:.1f},{y + k:.1f} M{x + k:.1f},{y - k:.1f} L{x - k:.1f},{y + k:.1f}',
               stroke='#fff', sw=2.4)

    def num(s, x, y, n, r=11):
        s.circ(x, y, r, C['blue'], 'none', 0)
        s.text(x, y + 4.5, str(n), 13, 'middle', 'bold', '#fff')

    def save(s, name):
        marks = ''.join(
            f'<marker id="ar-{n}" viewBox="0 0 10 10" refX="8.5" refY="5" markerWidth="7" markerHeight="7" '
            f'orient="auto-start-reverse"><path d="M0,0 L10,5 L0,10 z" fill="{c}"/></marker>'
            for n, c in [('red', C['red']), ('blue', C['blue']), ('green', C['green']), ('dark', '#333')])
        defs = (f'<defs>{marks}<pattern id="hatch" width="6" height="6" patternUnits="userSpaceOnUse" '
                f'patternTransform="rotate(45)"><rect width="6" height="6" fill="#c7d0da"/>'
                f'<line x1="0" y1="0" x2="0" y2="6" stroke="#8592a0" stroke-width="1.1"/></pattern>'
                f'<pattern id="knurl" width="5" height="5" patternUnits="userSpaceOnUse" patternTransform="rotate(30)">'
                f'<rect width="5" height="5" fill="{C["brass"]}"/><line x1="0" y1="0" x2="0" y2="5" '
                f'stroke="{C["brass_s"]}" stroke-width="1"/></pattern></defs>')
        body = '\n'.join(s.e)
        svg = (f'<svg xmlns="http://www.w3.org/2000/svg" viewBox="0 0 {s.w} {s.h}" width="{s.w}" height="{s.h}" '
               f'font-family="Helvetica, Arial, sans-serif">\n{defs}\n<rect width="{s.w}" height="{s.h}" fill="#ffffff"/>\n'
               f'{body}\n</svg>\n')
        with open(os.path.join(OUT, name), 'w') as f:
            f.write(svg)


# ---------------------------------------------------------------- shared geometry (mm, front view)
# D window, wide side at +X, on the header's side: that is where both boards have pins 1..8. The frame's CAD has it
# at -X, but the frame is the same after half a turn except for this window, so it goes in turned.
DCUT = [(5.4, 13.7), (-5.4, 12.2), (-5.4, -12.2), (5.4, -13.7)]
JY = 16.66
INSERTS = [(23.65, 23.65), (-23.65, -23.65)]
CORE2 = [(-22, 22), (22, -22)]                                           # H5 top-left, H6 bottom-right
TABS = {'H1': (18, 22), 'H2': (-18, 22), 'H3': (18, -22), 'H4': (-18, -22)}
HDR_X = 19.05


PARTS = [(-19, 3, 1.2), (-12, 5, 2.2), (8, 3, 1.0), (12.5, 4, 2.4), (18, 3, 1.4)]   # some parts on the panel side: y, width, height


def chamfer_sq(h, c):
    return [(-h + c, -h), (h - c, -h), (h, -h + c), (h, h - c), (h - c, h), (-h + c, h), (-h, h - c), (-h, -h + c)]


def wrap(t, n):
    out, cur = [], ''
    for w in t.split():
        if len(cur) + len(w) + 1 > n and cur:
            out.append(cur); cur = w
        else:
            cur = (cur + ' ' + w).strip()
    return out + [cur]


def frame_back(d, cx, cy, S, inserts=True, rods=False):
    """Frame seen from the back (panel side). Returns the mapping."""
    P = lambda x, y: (cx - x * S, cy - y * S)
    d.rect(cx - 31 * S, cy - 31 * S, 62 * S, 62 * S, C['frame'], C['frame_s'], 1.5, rx=4 * S)
    d.poly([P(*p) for p in DCUT], '#fff', C['frame_s'])
    for y in (JY, -JY):
        d.circ(*P(0, y), 1.65 * S, '#fff', C['frame_s'])
    for x, y in CORE2:
        d.circ(*P(x, y), 3.1 * S, '#c9d1da', C['frame_s'])
        d.circ(*P(x, y), 1.7 * S, '#fff', C['frame_s'])
    for x, y in INSERTS:
        if inserts:
            d.circ(*P(x, y), 2.7 * S, C['brass'], C['brass_s'], 1.5)
            d.circ(*P(x, y), 1.45 * S, '#fff' if not rods else C['steel'], C['brass_s'])
        else:
            d.circ(*P(x, y), 2.25 * S, '#fff', C['frame_s'])
    return P


# ---------------------------------------------------------------- step 1: inserts
def step1():
    d = D(720, 590, 'Step 1: Heat-set the two #6-32 inserts',
          'Insert #6-32, L 1/4", D 5.4 mm. They go in from the back of the frame (the face that lies on the panel).')
    S, cx, cy = 3.7, 200, 245
    P = frame_back(d, cx, cy, S)
    for (x, y), (tx, ty, anc) in zip(INSERTS, [(48, 104, 'start'), (352, 388, 'end')]):
        px, py = P(x, y)
        d.circ(px, py, 4.6 * S, 'none', C['red'], 2, 'stroke-dasharray="5 3"')
        lx, ly = (px - 14, py - 14) if anc == 'start' else (px + 14, py + 14)
        d.line(lx, ly, tx + (20 if anc == 'start' else -20), ty + (6 if anc == 'start' else -14), C['red'], 1.5)
        d.text(tx, ty, 'Insert', 13, anc, 'bold', C['red'])
    px, py = P(*CORE2[0])
    d.line(px + 2, py - 9, px + 12, 118, '#888', 1)
    d.text(px + 30, 112, 'Core2 / CoreS3 screw (step 8)', 11, 'end', fill=C['note'])
    px, py = P(*CORE2[1])
    d.line(px - 6, py + 8, 60, 362, '#888', 1)
    d.text(20, 376, 'Core2 / CoreS3 screw (step 8)', 11, 'start', fill=C['note'])
    d.text(cx, 410, 'Back of the frame', 13, 'middle', 'bold')
    d.text(cx, 426, '(the face that lies on the panel)', 11, 'middle', fill=C['note'])

    # big section of one post, back face up
    xc, y0, s = 520, 215, 15
    X = lambda u: xc + u * s
    Y = lambda z: y0 + z * s
    d.path(f'M{X(-10):.1f},{Y(0):.1f} L{X(-2.25):.1f},{Y(0):.1f} L{X(-2.25):.1f},{Y(6.6):.1f} L{X(2.25):.1f},{Y(6.6):.1f} '
           f'L{X(2.25):.1f},{Y(0):.1f} L{X(10):.1f},{Y(0):.1f} L{X(10):.1f},{Y(2):.1f} L{X(3.4):.1f},{Y(2):.1f} '
           f'L{X(3.4):.1f},{Y(7.2):.1f} L{X(-3.4):.1f},{Y(7.2):.1f} L{X(-3.4):.1f},{Y(2):.1f} L{X(-10):.1f},{Y(2):.1f} Z',
           'url(#hatch)', C['frame_s'], 1.3)
    zi = -2.6                                                    # insert part-way in
    d.rect(X(-2.7), Y(zi), 5.4 * s, 6.35 * s, 'url(#knurl)', C['brass_s'], 1.5)
    d.rect(X(-1.4), Y(zi), 2.8 * s, 6.35 * s, '#fff', C['brass_s'], 1)
    for k in range(1, 12):
        yy = Y(zi) + k * 6.35 * s / 12
        d.line(X(-1.4), yy, X(1.4), yy - 3, '#b08a20', 0.8)
    # iron
    d.path(f'M{X(-1.3):.1f},{Y(zi + 1.6):.1f} L{X(-1.3):.1f},{Y(-4.2):.1f} L{X(-2.4):.1f},{Y(-5.6):.1f} '
           f'L{X(-2.4):.1f},{Y(-9):.1f} L{X(2.4):.1f},{Y(-9):.1f} L{X(2.4):.1f},{Y(-5.6):.1f} L{X(1.3):.1f},{Y(-4.2):.1f} '
           f'L{X(1.3):.1f},{Y(zi + 1.6):.1f} Z', '#9aa3ab', '#4f575e', 1.4)
    d.text(X(3.2), Y(-7.6), ['Soldering iron with a', 'heat-set insert tip'], 11, 'start', fill=C['note'])
    d.line(X(-6.5), Y(-8), X(-6.5), Y(-3.4), C['red'], 2.5, 'end')
    d.text(X(-7.2), Y(-6.6), ['Straight down,', 'slowly'], 12, 'end', 'bold', C['red'])
    d.line(X(-11), Y(0), X(11.2), Y(0), C['red'], 1, dash='4 3')
    d.text(X(11.2), Y(0) - 6, 'back face', 11, 'end', fill=C['red'])
    d.line(X(-5.2), Y(0), X(-5.2), Y(6.6), '#555', 1, 'both')
    d.text(X(-5.6), Y(3.6), '6.6 mm', 11, 'end', fill=C['note'])
    d.text(X(4.0), Y(4.6), ['Stop when the insert', 'is flush with the', 'back face.'], 12, 'start', 'bold', C['red'])
    d.line(X(-1.0), Y(6.9), X(-4.6), Y(8.2), '#555', 1)
    d.text(X(-4.8), Y(8.2), ['Only 0.6 mm of plastic', 'closes the hole here.'], 11, 'end', fill=C['note'])

    # result checks
    d.line(20, 446, 700, 446, '#ddd', 1)
    d.text(20, 468, 'Check each insert:', 13, 'start', 'bold')
    cases = [(130, 'ok', 'Straight and flush'), (360, 'tilt', 'Tilted: the rod won\'t line up'),
             (590, 'proud', 'Standing out: the frame rocks')]
    s3, yb = 8.5, 492
    for cxm, kind, cap in cases:
        Xm = lambda u: cxm + u * s3
        Ym = lambda z: yb + z * s3
        d.path(f'M{Xm(-9):.1f},{Ym(0):.1f} L{Xm(9):.1f},{Ym(0):.1f} L{Xm(9):.1f},{Ym(2):.1f} L{Xm(3.4):.1f},{Ym(2):.1f} '
               f'L{Xm(3.4):.1f},{Ym(7.2):.1f} L{Xm(-3.4):.1f},{Ym(7.2):.1f} L{Xm(-3.4):.1f},{Ym(2):.1f} L{Xm(-9):.1f},{Ym(2):.1f} Z',
               'url(#hatch)', C['frame_s'], 1.1)
        zt = -1.2 if kind == 'proud' else 0
        rot = f'transform="rotate(9 {cxm:.1f} {Ym(0):.1f})"' if kind == 'tilt' else ''
        d.rect(Xm(-2.7), Ym(zt), 5.4 * s3, 6.35 * s3, 'url(#knurl)', C['brass_s'], 1.2, extra=rot)
        d.rect(Xm(-1.4), Ym(zt), 2.8 * s3, 6.35 * s3, '#fff', C['brass_s'], 0.8, extra=rot)
        ang = math.radians(9 if kind == 'tilt' else 0)
        d.line(cxm, Ym(0), cxm + math.sin(ang) * 42, Ym(0) - math.cos(ang) * 42, C['blue'], 1.2, dash='5 3')
        (d.ok if kind == 'ok' else d.bad)(cxm - 92, Ym(1))
        d.text(cxm, 572, cap, 12, 'middle', 'bold' if kind == 'ok' else 'normal')
    d.save('asm_1_inserts.svg')


# ---------------------------------------------------------------- step 2: M-Bus header
def step2():
    d = D(730, 380, 'Step 2: Solder the 30-pin M-Bus header (J2)',
          'Short pins into the board from the unit side. Plastic flat on the board.')
    s, yb = 4.4, 205
    cases = [(125, 'ok', 'Flat and square'), (365, 'gap', 'Gap under the plastic'), (605, 'tilt', 'Tilted')]
    for cx, kind, cap in cases:
        X = lambda y: cx + y * s
        d.rect(X(-23), yb, 46 * s, 1.6 * s, C['pcb'], C['pcb_s'], 1.2)
        if kind == 'ok':
            for yo, w, h in PARTS:
                d.rect(X(yo - w / 2), yb + 1.6 * s, w * s, h * s, '#444', '#222', 0.8)
        lift = 2.0 if kind == 'gap' else 0
        g = []
        top = yb - lift * s
        g.append(f'<rect x="{X(-19.05):.1f}" y="{top - 2.5 * s:.1f}" width="{38.1 * s:.1f}" height="{2.5 * s:.1f}" fill="{C["blk"]}" stroke="#000" stroke-width="1"/>')
        for i in range(15):
            y = -17.78 + i * 2.54
            g.append(f'<rect x="{X(y) - 1.4:.1f}" y="{top - (2.5 + 5.84) * s:.1f}" width="2.8" height="{(2.5 + 5.84 + 3.05) * s:.1f}" fill="{C["gold"]}" stroke="#8a6a10" stroke-width="0.4"/>')
        rot = f' transform="rotate(-4 {X(-19.05):.1f} {yb:.1f})"' if kind == 'tilt' else ''
        d.add(f'<g{rot}>' + ''.join(g) + '</g>')
        if kind == 'gap':
            d.line(X(19.05), yb - lift * s / 2, X(23), yb - 14, C['red'], 1.2)
            d.circ(X(19.05), yb - lift * s / 2, 6, 'none', C['red'], 1.5)
            d.text(X(23.4), yb - 16, 'gap', 12, 'start', 'bold', C['red'])
        (d.ok if kind == 'ok' else d.bad)(cx - 90, 108)
        d.text(cx, 290, cap, 13, 'middle', 'bold' if kind == 'ok' else 'normal')
    cx = 125; X = lambda y: cx + y * s
    d.line(X(12), yb - 34, X(16), yb - 54, '#555', 1)
    d.text(X(16), yb - 58, 'long pins: into the Core2 / CoreS3', 11, 'middle', fill=C['note'])
    d.text(cx, yb + 40, 'panel side down: solder here', 11, 'middle', fill=C['note'])
    d.text(365, 312, ['The Core2 / CoreS3 won\'t', 'seat fully; pins may not reach.'], 11, 'middle', fill=C['note'])
    d.text(605, 312, ['The Core2 / CoreS3 can\'t', 'go on straight.'], 11, 'middle', fill=C['note'])
    d.text(20, 362, 'Tip: solder one pin at each end first, check flat and square, reheat to correct, then solder the other 28 pins.',
           12, 'start', fill=C['txt'])
    d.save('asm_2_header.svg')


# ---------------------------------------------------------------- step 3: DA-15 in the frame (exploded side view)
def step3():
    d = D(800, 640, 'Step 3: Fit the DA-15 (J1) using the frame as the jig',
          'Side view, frame cut through the middle. Solder only after the board sits flat and the jackposts and a male plug are in.')
    S, cx, base = 6, 300, 470
    X = lambda y: cx + y * S
    Y = lambda z: base - z * S

    # frame (section at x = 0): far side first
    d.rect(X(-25.2), Y(8.8), 50.4 * S, 6.8 * S, C['far'], 'none', 0)
    d.rect(X(-19.95), Y(2), 39.9 * S, 2 * S, C['far'], 'none', 0)
    for sg in (1, -1):
        d.rect(X(sg * 20 if sg > 0 else -25.2), Y(7.2), 5.2 * S, 5.2 * S, '#d3dae2', '#8592a0', 1)
    for sg in (1, -1):
        m = lambda pts: [(X(sg * y), Y(z)) for y, z in pts]
        d.poly(m([(31, 0), (18.31, 0), (18.31, 0.8), (19.16, 0.8), (19.16, 1.2), (19.95, 1.2), (19.95, 2), (25.2, 2),
                  (25.2, 8.8), (31, 8.8)]), 'url(#hatch)', C['frame_s'], 1.3)
        d.poly(m([(15.01, 0), (12.95, 0), (12.95, 1.2), (14.16, 1.2), (14.16, 0.8), (15.01, 0.8)]),
               'url(#hatch)', C['frame_s'], 1.3)
    d.text(X(-31) - 8, Y(4.4) + 4, 'Frame', 13, 'end', 'bold')
    d.text(X(-31) - 8, Y(4.4) + 20, '(lying on its back)', 11, 'end', fill=C['note'])
    d.text(X(22.6), Y(7.2) - 6, 'support', 10, 'middle', fill=C['note'])

    # DA-15, lifted 17 mm
    dz = 17
    d.rect(X(-12.3), Y(1.2 + dz), 24.6 * S, 7.2 * S, C['steel'], C['steel_s'], 1.3)
    d.rect(X(-19.575), Y(2.2 + dz), 39.15 * S, 1.0 * S, C['steel'], C['steel_s'], 1.3)
    for yj in (JY, -JY):
        d.rect(X(yj - 2.38), Y(4.7 + dz), 4.76 * S, 2.5 * S, '#a7afb7', C['steel_s'], 1.1)
    d.rect(X(-13.85), Y(7.2 + dz), 27.7 * S, 5.0 * S, C['blk'], '#000', 1.2)
    for i in range(8):
        y = -9.695 + i * 2.77
        d.rect(X(y) - 2, Y(11.0 + dz), 4, 3.8 * S, C['gold'], '#8a6a10', 0.6)
    d.text(X(-19.6) - 8, Y(3 + dz) + 4, 'DA-15 (J1)', 13, 'end', 'bold')
    d.text(X(-19.6) - 8, Y(3 + dz) + 20, 'shell down, pins up', 11, 'end', fill=C['note'])

    # PCBA, lifted 28 mm
    pz = 28
    d.rect(X(-25), Y(8.8 + pz), 50 * S, 1.6 * S, C['pcb'], C['pcb_s'], 1.3)
    for yo, w, h in PARTS:
        d.rect(X(yo - w / 2), Y(8.8 + pz) + 1.6 * S, w * S, h * S, '#444', '#222', 0.8)
    d.rect(X(-19.05), Y(11.3 + pz), 38.1 * S, 2.5 * S, C['blk'], '#000', 1)
    for i in range(15):
        y = -17.78 + i * 2.54
        d.rect(X(y) - 1.5, Y(17.14 + pz), 3, (17.14 - 5.75) * S, C['gold'], '#8a6a10', 0.5)
    d.text(X(-25) - 8, Y(8 + pz) + 4, 'Board (PCBA)', 13, 'end', 'bold')
    d.text(X(-25) - 8, Y(8 + pz) + 20, ['panel side', '("DA-15 THIS SIDE")', 'faces DOWN'], 11, 'end', fill=C['red'])
    d.text(X(0), Y(17.14 + pz) - 8, 'M-Bus header from step 2 (on top)', 11, 'middle', fill=C['note'])

    # jackposts, 13 mm below
    jz = -13
    for yj in (JY, -JY):
        d.rect(X(yj - 2.75), Y(0 + jz), 5.5 * S, 4.8 * S, '#a7afb7', C['steel_s'], 1.2)
        d.rect(X(yj - 1.42), Y(4.7 + jz), 2.84 * S, 4.7 * S, C['steel'], C['steel_s'], 1)
        for k in range(5):
            yy = Y(4.7 + jz) + 3 + k * 5
            d.line(X(yj - 1.42), yy, X(yj + 1.42), yy - 2, C['steel_s'], 0.7)
        d.line(X(yj), Y(4.7 + jz) - 4, X(yj), Y(4.7 + dz), C['blue'], 1, dash='6 4')
    d.text(X(0), Y(jz - 4.8) + 18, '4-40 jackposts (2×), screwed in from the back', 12, 'middle', 'bold')

    # motion arrows
    for yy in (28,):
        d.line(X(yy), Y(7 + pz), X(yy), Y(12 + dz), '#333', 2, 'end')
        d.line(X(yy), Y(0.5 + dz), X(yy), Y(10.5), '#333', 2, 'end')
    for yj in (JY + 5.5, -JY - 5.5):
        d.line(X(yj), Y(jz - 3), X(yj), Y(-1.5), '#333', 2, 'end')

    # numbers
    d.num(X(12.3) + 16, Y(-2 + dz), 1)
    d.num(X(25) + 16, Y(8 + pz), 2)
    d.num(X(31) + 16, Y(7.2), 3)
    d.num(X(-JY - 2.75) - 16, Y(-2.4 + jz), 4)
    d.num(X(-13.85) - 16, Y(9 + dz), 5)

    # legend
    lx, ly = 548, 74
    items = [(1, 'DA-15 into the frame from the open side: the shell goes through the D-shaped window and the flange '
                 'lies in its pocket. Wide side of the D to the wide side of the window (see below): it also goes in the '
                 'wrong way round.'),
             (2, 'Board on top, panel side down (rev B: "DA-15 THIS SIDE", rev A: the two optocouplers). The DA-15 '
                 'pins come up through the board.'),
             (3, 'Press the board down. It must lie flat on the four supports and on the DA-15: no gap at any corner.'),
             (4, 'Screw the two 4-40 jackposts in from the back, through the frame into the DA-15. Snug only: '
                 'they clamp the connector square to the frame.'),
             (5, 'Plug a male DA-15 in from the back: it holds the pins in line. Then solder all 15 pins from the top.')]
    for n, t in items:
        d.num(lx + 11, ly + 1, n)
        ls = wrap(t, 36)
        d.text(lx + 30, ly + 5, ls, 12, 'start', lh=15.5)
        ly += 15.5 * len(ls) + 13

    # inset: frame from the open side, D window orientation
    s2, icx, icy = 2.5, 672, 560
    Pf = lambda x, y: (icx + x * s2, icy - y * s2)
    d.text(icx, icy - 31 * s2 - 12, 'Frame from the open side', 12, 'middle', 'bold')
    d.rect(icx - 31 * s2, icy - 31 * s2, 62 * s2, 62 * s2, C['frame'], C['frame_s'], 1.2, rx=4 * s2)
    d.poly([Pf(*p) for p in chamfer_sq(25.2, 2.12)], '#eef1f4', C['frame_s'], 1)
    d.rect(icx - 6.65 * s2, icy - 19.95 * s2, 13.3 * s2, 39.9 * s2, '#d8dee5', C['frame_s'], 0.8, rx=2)
    d.poly([Pf(*p) for p in DCUT], '#fff', C['frame_s'], 1.2)
    for y in (JY, -JY):
        d.circ(*Pf(0, y), 1.65 * s2, '#fff', C['frame_s'], 0.8)
    d.line(icx + 40, icy, Pf(5.4, 0)[0] + 2, icy, C['red'], 1.8, 'end')
    d.text(icx + 17, icy - 26, ['wide', 'side'], 10, 'start', 'bold', C['red'])
    d.rect(icx + (HDR_X - 2.54) * s2, icy - 19.05 * s2, 5.08 * s2, 38.1 * s2, 'none', C['blue'], 1, extra='stroke-dasharray="3 3"')
    d.text(icx - 31 * s2 - 8, icy - 12, ['The wide side of the', 'D is on the side of', 'the M-Bus header', '(dashed)'], 11, 'end', fill=C['note'])
    d.save('asm_3_da15.svg')


# ---------------------------------------------------------------- step 4: trim + clean
def step4():
    d = D(720, 330, 'Step 4: Trim the DA-15 pins, clean the board',
          'The Core2 / CoreS3 sits directly on this side of the board, so the pins must be short.')
    for cx, kind in ((140, 'before'), (400, 'after')):
        s, yb = 22, 210
        d.rect(cx - 110, yb, 220, 1.6 * s, C['pcb'], C['pcb_s'], 1.2)
        for k in (-1, 0, 1):
            x = cx + k * 2.77 * s
            top = yb - (3.0 if kind == 'before' else 0.8) * s
            d.rect(x - 0.35 * s, top, 0.7 * s, yb + 1.6 * s + 30 - top, C['gold'], '#8a6a10', 0.8)
            d.path(f'M{x - 1.1 * s:.1f},{yb:.1f} Q{x - 0.4 * s:.1f},{yb - 0.25 * s:.1f} {x - 0.35 * s:.1f},{yb - 0.65 * s:.1f} '
                   f'L{x + 0.35 * s:.1f},{yb - 0.65 * s:.1f} Q{x + 0.4 * s:.1f},{yb - 0.25 * s:.1f} {x + 1.1 * s:.1f},{yb:.1f} Z',
                   '#c9ced3', '#7d858c', 1)
        d.rect(cx - 70, yb + 1.6 * s, 140, 30, C['blk'], '#000', 1)
        if kind == 'before':
            d.line(cx - 104, yb - 0.85 * s, cx + 104, yb - 0.85 * s, C['red'], 1.6, dash='6 4')
            d.text(cx, yb - 3.6 * s, 'cut here', 13, 'middle', 'bold', C['red'])
            d.text(cx, 290, 'Before', 13, 'middle', 'bold')
        else:
            d.line(cx + 2.77 * s + 22, yb, cx + 2.77 * s + 22, yb - 0.8 * s, '#333', 1.2, 'both')
            d.text(cx + 2.77 * s + 28, yb - 4, '≤ 1 mm', 13, 'start', 'bold')
            d.ok(cx - 92, 110)
            d.text(cx, 290, 'After: short and smooth', 13, 'middle', 'bold')
        d.text(cx + 106, yb - 5.5 * s, 'Core2 / CoreS3 side up', 11, 'end', fill=C['note'])
    d.line(520, 80, 520, 300, '#ddd', 1)
    # cleaning
    bx, by = 600, 150
    d.rect(bx - 22, by - 30, 44, 80, '#e8eef7', '#5b7aa6', 1.5, rx=6)
    d.rect(bx - 12, by - 44, 24, 14, '#5b7aa6', '#3c5a85', 1, rx=2)
    d.text(bx, by + 14, 'IPA', 14, 'middle', 'bold', '#3c5a85')
    d.path(f'M{bx + 40},{by + 40} L{bx + 92},{by - 12}', stroke='#8b5a2b', sw=6)
    d.rect(bx + 26, by + 34, 18, 22, '#f3d9a4', '#a8844a', 1, extra=f'transform="rotate(45 {bx + 35} {by + 45})"')
    d.text(610, 246, ['Brush off the flux on both', 'sides with isopropyl alcohol.', 'Let the board dry completely.'],
           12, 'middle', lh=16)
    d.save('asm_4_trim_clean.svg')


# ---------------------------------------------------------------- the two sides of the boards
def pcb(d, cx, cy, S, panel, holes=True):
    """Bare board with J1 / J2 holes, seen from the unit side or (panel) the panel side. Returns the mapping (board mm, unit side)."""
    m = -1 if panel else 1
    P = lambda x, y: (cx + m * x * S, cy - y * S)
    d.poly([P(*p) for p in chamfer_sq(25, 2)], C['pcb'], C['pcb_s'], 1.4)
    for x, y in list(TABS.values()):
        d.circ(*P(x, y), 1.1 * S, '#fff', C['pcb_s'], 0.8)
    for x, y in CORE2:
        d.circ(*P(x, y), 1.6 * S, '#fff', C['pcb_s'], 0.8)
    for y in (JY, -JY):
        d.circ(*P(0, y), 1.9 * S, '#fff', C['gold'], 1.2)
    for n in range(1, 31):
        d.circ(*P(*mbus(n)), 0.75 * S, C['gold'], '#8a6a10', 0.5)
    for n in range(1, 16):
        d.circ(*P(*da15(n)), 0.75 * S, C['gold'], '#8a6a10', 0.5)
    return P


def mbus(n):
    """M-Bus pin position (mm, seen from the unit side): odd pins on the outside, 1 / 2 at the top."""
    return HDR_X + (1.27 if n % 2 else -1.27), 17.78 - 2.54 * ((n - 1) // 2)


def da15(n):
    """DA-15 pin position (mm, seen from the unit side): 1..8 on the header's side."""
    return (1.42, 9.695 - 2.77 * (n - 1)) if n <= 8 else (-1.42, 8.31 - 2.77 * (n - 9))


def sides():
    d = D(780, 760, 'The two sides of the board', 'The header (J2) goes on the unit side, the DA-15 (J1) on the panel side.')
    W = '#fff'
    vert = lambda x, y: f'transform="rotate(-90 {x:.1f} {y:.1f})"'
    d.text(255, 84, 'Unit side', 15, 'middle', 'bold'); d.text(255, 101, 'the Core2 / CoreS3 sits here', 12, 'middle', fill=C['note'])
    d.text(595, 84, 'Panel side', 15, 'middle', 'bold'); d.text(595, 101, 'faces the frame and the panel', 12, 'middle', fill=C['note'])
    S = 6
    # rev B: only the markings that matter
    d.text(16, 250, 'Rev B', 18, 'start', 'bold')
    d.text(16, 270, ['Read the', 'printing'], 12, 'start', fill=C['note'])
    P = pcb(d, 255, 270, S, False)
    d.rect(P(HDR_X - 2.6, 0)[0], P(0, 19.1)[1], 5.2 * S, 38.2 * S, 'none', W, 1.4)
    x, y = P(23.4, 9.5); d.text(x, y, 'M-BUS HEADER THIS SIDE', 11, 'middle', 'bold', W, extra=vert(x, y))
    d.text(*P(0, -20.8), 'DA-15 OTHER SIDE', 11, 'middle', 'bold', W)
    P = pcb(d, 595, 270, S, True)
    d.rect(P(6.3, 0)[0], P(0, 19.6)[1], 12.6 * S, 39.2 * S, 'none', W, 1.4)
    x, y = P(22.1, 9); d.text(x, y, 'M-BUS HEADER OTHER SIDE', 10.5, 'middle', 'bold', W, extra=vert(x, y))
    d.text(*P(0, 13), 'DA-15', 11, 'middle', 'bold', W); d.text(*P(0, 11.2), 'THIS SIDE', 11, 'middle', 'bold', W)
    d.text(*P(0, -23), 'IGN-MC adapter rev B', 10.5, 'middle', 'bold', W)
    for n, x, y in ((1, 5.0, 9.1), (8, 5.0, -10.3), (9, -5.0, 7.7), (15, -5.0, -8.9)):
        d.text(*P(x, y), str(n), 11, 'middle', 'bold', W)
    for n, dy in ((1, 1.5), (2, 1.5), (29, -2.9), (30, -2.9)):
        x, y = mbus(n); d.text(*P(x, y + dy), str(n), 10, 'middle', 'bold', W)
    # rev A: no markings, only parts
    d.text(16, 580, 'Rev A', 18, 'start', 'bold')
    d.text(16, 600, ['Look for the', 'optocouplers'], 12, 'start', fill=C['note'])
    P = pcb(d, 255, 595, S, False)
    d.rect(P(HDR_X - 2.6, 0)[0], P(0, 19.1)[1], 5.2 * S, 38.2 * S, 'none', W, 1.4)
    d.text(*P(23.2, -0.4), 'J2', 10, 'middle', 'bold', W)
    P = pcb(d, 595, 595, S, True)
    d.rect(P(6.3, 0)[0], P(0, 19.6)[1], 12.6 * S, 39.2 * S, 'none', W, 1.4)
    for yo in (10.5, -10.5):
        for k in (-1, 0, 1):
            d.rect(P(11.9 - k * 2.54, 0)[0] - 4, P(0, yo + 4.9)[1], 8, 9.8 * S, '#c9ced3', '#7d858c', 0.6)
        d.rect(P(11.9 + 4.3, 0)[0], P(0, yo + 3.2)[1], 8.6 * S, 6.4 * S, '#e8e8e2', '#555', 1.2)
        d.text(*P(11.9, yo - 0.7), 'U4' if yo > 0 else 'U5', 12, 'middle', 'bold')
    d.text(*P(0, -23), 'PMag M5 Stack Core 2 adapter rev A', 10.5, 'middle', 'bold', W)
    d.save('asm_0_sides.svg')


# ---------------------------------------------------------------- step 4: meter check
def meter():
    d = D(780, 440, 'Step 4: Check with a multimeter, before any power', 'Panel side, no unit fitted. Pins 1, 2, 29 and 30 are printed on rev B; rev A has the same layout.')
    S, cx, cy = 6.6, 400, 245
    P = pcb(d, cx, cy, S, True)
    # DA-15, looking into its socket
    m = lambda pts: [P(x, y) for x, y in pts]
    d.rect(P(6.3, 0)[0], P(0, 19.6)[1], 12.6 * S, 39.2 * S, C['steel'], C['steel_s'], 1.2)
    for y in (JY, -JY):
        d.circ(*P(0, y), 2.4 * S, '#a7afb7', C['steel_s'], 1)
    d.poly(m([(4.2, 12.4), (-4.2, 11.0), (-4.2, -11.0), (4.2, -12.4)]), '#f4f4f4', C['steel_s'], 1.6)
    hot = {5: C['red'], 11: C['orange'], 13: '#111'}
    for n in range(1, 16):
        x, y = P(*da15(n))
        d.circ(x, y, 1.1 * S if n in hot else 0.8 * S, hot.get(n, '#fff'), '#777', 0.8)
        if n in hot:
            d.text(x, y + 3.5, str(n), 9.5, 'middle', 'bold', '#fff')
    def lead(x, y, lab, col, right, ty):
        ex = cx + 27.5 * S if right else cx - 27.5 * S
        d.line(x, y, ex, ty, col, 1.4)
        d.text(ex + (6 if right else -6), ty + 4, lab, 12, 'start' if right else 'end', 'bold', col)
    for n in (1, 3, 5):
        x, y = P(*mbus(n)); d.circ(x, y, 1.0 * S, '#111', '#fff', 0.8)
        lead(x, y, f'M-Bus {n}: ground', '#111', False, y)
    x, y = P(*mbus(12)); d.circ(x, y, 1.0 * S, C['blue'], '#fff', 0.8); lead(x, y, 'M-Bus 12: 3.3 V', C['blue'], False, y)
    x, y = P(*mbus(28)); d.circ(x, y, 1.0 * S, C['red'], '#fff', 0.8); lead(x, y, 'M-Bus 28: 5 V', C['red'], False, y)
    for n, lab, col in ((11, 'DA-15 pin 11: backup (rev B)', C['orange']), (5, 'DA-15 pin 5: +12 V', C['red']), (13, 'DA-15 pin 13: ground', '#111')):
        x, y = P(*da15(n)); lead(x, y, lab, col, True, {11: y - 40, 5: y + 0, 13: y + 40}[n])
    for n, dy in ((1, 1.5), (2, 1.5), (29, -2.9), (30, -2.9)):
        x, y = mbus(n); d.text(*P(x, y + dy), str(n), 10, 'middle', 'bold', '#fff')
    d.save('asm_4_meter.svg')


# ---------------------------------------------------------------- step 5: board into the frame
def step5():
    d = D(720, 520, 'Step 5: Screw the board into the frame',
          'Seen from the open side, where the Core2 / CoreS3 goes. Top of the drawing = top of its screen.')
    S, cx, cy = 5.4, 280, 275
    P = lambda x, y: (cx + x * S, cy - y * S)
    d.rect(cx - 31 * S, cy - 31 * S, 62 * S, 62 * S, C['frame'], C['frame_s'], 1.5, rx=4 * S)
    d.poly([P(*p) for p in chamfer_sq(25.2, 2.12)], '#c9d1da', C['frame_s'], 1)
    d.poly([P(*p) for p in chamfer_sq(25, 2)], C['pcb'], C['pcb_s'], 1.4)
    # header J2
    d.rect(*P(HDR_X - 2.54, 19.05), 5.08 * S, 38.1 * S, C['blk'], '#000', 1)
    for i in range(15):
        for xo in (-1.27, 1.27):
            d.circ(*P(HDR_X + xo, -17.78 + i * 2.54), 0.45 * S, C['gold'], '#8a6a10', 0.5)
    # DA-15 joints
    for i in range(8):
        d.circ(*P(1.42, -9.695 + i * 2.77), 0.7 * S, '#c9ced3', '#7d858c', 0.8)
    for i in range(7):
        d.circ(*P(-1.42, -8.31 + i * 2.77), 0.7 * S, '#c9ced3', '#7d858c', 0.8)
    d.text(cx, P(0, -14)[1] + 14, 'DA-15', 11, 'middle', 'bold', '#fff')
    # H1..H4 screws
    lab = {'H1': (520, 120, 'start'), 'H2': (60, 104, 'start'), 'H3': (520, 450, 'start'), 'H4': (24, 450, 'start')}
    for h, (x, y) in TABS.items():
        px, py = P(x, y)
        d.circ(px, py, 1.6 * S, C['steel'], C['steel_s'], 1.3)
        d.line(px - 0.9 * S, py, px + 0.9 * S, py, C['steel_s'], 1.4)
        d.line(px, py - 0.9 * S, px, py + 0.9 * S, C['steel_s'], 1.4)
        tx, ty, anc = lab[h]
        d.line(px + (8 if tx > cx else 0), py + (0 if tx > cx else (-10 if y > 0 else 10)), tx - 6 if tx > cx else tx + 100, ty - (4 if (tx > cx or y > 0) else 16) + (6 if (tx < cx and y > 0) else 0), C['blue'], 1.3)
        d.text(tx, ty, f'{h}: M1.7 × 5', 13, anc, 'bold', C['blue'])
    for x, y in CORE2:
        px, py = P(x, y)
        d.circ(px, py, 1.6 * S, '#e9ecef', C['pcb_s'], 1)
        d.circ(px, py, 2.6 * S, 'none', C['orange'], 2, 'stroke-dasharray="4 3"')
    d.text(8, 196, ['H5: leave empty', '(M3 screw, step 8)'], 11, 'start', fill=C['orange'])
    d.line(90, 184, P(-22, 22)[0] - 12, P(-22, 22)[1] + 6, C['orange'], 1.2)
    d.text(520, 404, ['H6: leave empty', '(M3 screw, step 8)'], 11, 'start', fill=C['orange'])
    d.line(518, 400, P(22, -22)[0] + 14, P(22, -22)[1] - 4, C['orange'], 1.2)
    lx, ly = 520, 190
    for n, t in [(1, 'Jackposts back in from the back, as in step 3 (snug).'),
                 (2, 'Four M1.7 × 5 screws in H1 to H4. They thread into the plastic: turn gently, stop when snug.'),
                 (3, 'H5 and H6 stay empty.')]:
        d.num(lx + 11, ly + 1, n)
        ls = wrap(t, 26)
        d.text(lx + 30, ly + 5, ls, 12, 'start', lh=15.5)
        ly += 15.5 * len(ls) + 13
    d.save('asm_5_board_screws.svg')


# ---------------------------------------------------------------- step 6: open the unit (schematic)
def step6():
    """Core2 and CoreS3 Lite: back plate off, battery out."""
    d = D(720, 400, 'Step 6: Open the Core2 or CoreS3 Lite, take out the battery',
          'Schematic: the inside of your unit may look different.')
    panels = ((130, 'plate'), (360, 'battery'), (590, 'ready'))
    S = 3.0
    for i, (cx, kind) in enumerate(panels):
        cy = 205
        d.rect(cx - 27 * S, cy - 27 * S, 54 * S, 54 * S, C['core'], '#111', 2, rx=6 * S)
        if kind == 'plate':
            d.rect(cx - 24 * S, cy - 24 * S, 48 * S, 48 * S, '#4a4a4a', '#222', 1.5, rx=4 * S)
            d.rect(cx - 15 * S, cy - 8 * S, 30 * S, 16 * S, '#f2f2f2', '#999', 1, rx=2)
            d.text(cx, cy + 4, 'back plate', 11, 'middle', fill='#555')
            for sx, sy in ((-1, 1), (1, -1), (-1, -1), (1, 1)):
                d.circ(cx + sx * 21 * S, cy - sy * 21 * S, 2.2 * S, '#888', '#333', 1, 'stroke-dasharray="2 2"')
            d.text(cx, cy + 27 * S + 22, ['Remove the screws that', 'hold the back plate, lift it off.'], 12, 'middle')
        if kind == 'battery':
            d.rect(cx - 24 * S, cy - 24 * S, 48 * S, 48 * S, '#1e3d2a', '#0d2416', 1.5, rx=3 * S)
            d.rect(cx - 6 * S, cy - 18 * S, 26 * S, 32 * S, '#a9b9c9', '#55687b', 1.5, rx=2 * S)
            d.text(cx + 7 * S, cy - 2, 'battery', 12, 'middle', 'bold', '#2d3d4d')
            d.path(f'M{cx - 6 * S},{cy + 8 * S} C{cx - 14 * S},{cy + 10 * S} {cx - 14 * S},{cy + 16 * S} {cx - 16 * S},{cy + 18 * S}',
                   stroke=C['red'], sw=2.2)
            d.path(f'M{cx - 6 * S},{cy + 10 * S} C{cx - 12 * S},{cy + 12 * S} {cx - 12 * S},{cy + 17 * S} {cx - 14 * S},{cy + 19 * S}',
                   stroke='#111', sw=2.2)
            d.rect(cx - 21 * S, cy + 17 * S, 9 * S, 4 * S, '#f1f1f1', '#777', 1)
            d.line(cx - 16.5 * S, cy + 21.5 * S, cx - 16.5 * S, cy + 30 * S, C['red'], 2.2, 'end')
            d.line(cx + 22 * S, cy - 4 * S, cx + 34 * S, cy - 12 * S, C['red'], 2.2, 'end')
            d.text(cx, cy + 27 * S + 22, ['Unplug the battery (pull the', 'plug, not the wires), lift it out.'], 12, 'middle')
        if kind == 'ready':
            d.rect(cx - 24 * S, cy - 24 * S, 48 * S, 48 * S, '#1e3d2a', '#0d2416', 1.5, rx=3 * S)
            hx = cx - HDR_X * S                                    # back view: the M-Bus socket is on the left
            d.rect(hx - 2.54 * S, cy - 19.05 * S, 5.08 * S, 38.1 * S, '#111', '#000', 1)
            for k in range(15):
                for xo in (-1.27, 1.27):
                    d.rect(hx + xo * S - 1.5, cy + (-17.78 + k * 2.54) * S - 1.5, 3, 3, '#555', 'none', 0)
            d.rect(hx - 4 * S, cy - 21 * S, 8 * S, 42 * S, 'none', C['green'], 2, rx=3)
            d.text(hx + 7 * S, cy - 4, ['M-Bus socket:', 'the header from', 'step 2 goes in here'], 11, 'start', fill='#d6f5e3')
            d.text(cx, cy + 27 * S + 22, ['Ready: back open, no battery.',
                                          'Keep the plate and screws aside.'], 12, 'middle')
        d.num(cx - 27 * S - 4, cy - 27 * S - 6, i + 1)
    d.rect(20, 360, 680, 30, '#fbeaea', C['red'], 1, rx=4)
    d.text(360, 380, 'LiPo battery: don\'t bend, puncture or short it. Recycle it. IGN-MC runs without it.', 12,
           'middle', 'bold', C['red'])
    d.save('asm_6_core2_prep.svg')


# ---------------------------------------------------------------- step 7: Core2 onto the pins
def step7():
    d = D(740, 470, 'Step 7: Put the Core2 / CoreS3 on the header: all 30 pins in their holes',
          'This is the step that matters most. Look from two sides before you press.')
    # side view
    S, cx, yb = 4.0, 175, 300
    X = lambda y: cx + y * S
    d.rect(X(-31), yb, 62 * S, 8.8 * S, C['frame'], C['frame_s'], 1.2, rx=3)
    d.rect(X(-25), yb - 1.6 * S + 1.6 * S, 50 * S, 1.6 * S, C['pcb'], C['pcb_s'], 1)
    d.rect(X(-19.05), yb - 2.5 * S, 38.1 * S, 2.5 * S, C['blk'], '#000', 1)
    for i in range(15):
        d.rect(X(-17.78 + i * 2.54) - 1.2, yb - 8.34 * S, 2.4, 5.84 * S, C['gold'], '#8a6a10', 0.4)
    gap = 9
    d.rect(X(-27), yb - (8.34 + gap + 14) * S, 54 * S, 14 * S, C['core'], '#111', 1.5, rx=4 * S)
    d.rect(X(-19.05), yb - (8.34 + gap) * S - 3 * S, 38.1 * S, 3 * S, '#111', '#000', 1)
    for i in range(15):
        d.rect(X(-17.78 + i * 2.54) - 1.6, yb - (8.34 + gap) * S - 2, 3.2, 2, '#666', 'none', 0)
    for i in (0, 14):
        y = X(-17.78 + i * 2.54)
        d.line(y, yb - (8.34 + gap) * S + 2, y, yb - 8.34 * S - 3, C['blue'], 1, dash='4 3')
    d.line(X(-34), yb - (8.34 + gap + 10) * S, X(-34), yb - 9 * S, '#333', 2.2, 'end')
    d.line(X(34), yb - (8.34 + gap + 10) * S, X(34), yb - 9 * S, '#333', 2.2, 'end')
    d.text(X(0), yb - (8.34 + gap + 7) * S + 4, 'Core2 / CoreS3 (back open)', 12, 'middle', 'bold', '#ddd')
    d.text(X(0), yb + 8.8 * S + 22, ['Line up both ends of the socket over the pins,', 'then lower the Core2 / CoreS3 straight down.',
                                    'Press evenly. If it doesn\'t go easily, lift it', 'off and look again: never force it.'],
           12, 'middle', lh=16)

    # top views
    s, x0 = 3.6, 430
    rows = [('ok', 'All 30 pins in the socket', 0, 0), ('bad', 'One pin off along the header', 2.54, 0),
            ('bad', 'One row off', 0, 2.54)]
    for k, (kind, cap, dy, dx) in enumerate(rows):
        yc = 120 + k * 92
        for i in range(15):
            for r in (-1.27, 1.27):
                px, py = x0 + 20 + (i * 2.54 + 1.27) * s, yc + r * s
                inside = (0 <= i * 2.54 + 1.27 - dy <= 38.1) and (abs(r - dx) <= 2.54)
                d.circ(px, py, 0.55 * s + 0.5, C['gold'] if inside else C['red'], '#8a6a10' if inside else '#7b1d14', 0.6)
        d.rect(x0 + 20 + dy * s, yc - 2.54 * s + dx * s, 38.1 * s, 5.08 * s, 'none',
               C['green'] if kind == 'ok' else C['red'], 2, rx=2)
        (d.ok if kind == 'ok' else d.bad)(x0, yc)
        d.text(x0 + 20, yc + 30, cap, 12, 'start', 'bold' if kind == 'ok' else 'normal')
    d.text(x0 + 20, 86, 'Seen from above: pins (dots), its socket (frame)', 11, 'start', fill=C['note'])
    d.rect(20, 418, 700, 42, '#fbeaea', C['red'], 1, rx=4)
    d.text(370, 435, ['A Core2 / CoreS3 put on one pin or one row off connects the wrong pins, for example 5 V to a signal pin.',
                      'It can damage the unit or the board as soon as power is applied.'], 12, 'middle', 'bold', C['red'], lh=16)
    d.save('asm_7_core2_pins.svg')


# ---------------------------------------------------------------- step 8: Core2 screws
def step8():
    d = D(740, 460, 'Step 8: Screw the unit to the frame (two M3 screws, different lengths)',
          'From the back, through the frame and the board, into the Core2 or CoreS3.')
    # front view
    S, cx, cy = 2.9, 135, 215
    d.rect(cx - 27 * S, cy - 27 * S, 54 * S, 54 * S, C['core'], '#111', 2, rx=6 * S)
    d.rect(cx - 21 * S, cy - 21 * S, 42 * S, 31 * S, '#0b0b0b', '#444', 1)
    for k in (-1, 0, 1):
        d.circ(cx + k * 13 * S, cy + 17 * S, 2.6, C['red'], 'none', 0)
    for (x, y), lab, col in ((CORE2[0], 'M3 × 18', C['blue']), (CORE2[1], 'M3 × 22', C['red'])):
        px, py = cx + x * S, cy - y * S
        d.circ(px, py, 9, 'none', col, 2.4)
        ty = cy - 27 * S - 10 if y > 0 else cy + 27 * S + 22
        d.text(px, ty, lab, 14, 'middle', 'bold', col)
    d.text(cx, cy + 27 * S + 50, 'Front: which corner gets which', 12, 'middle', 'bold')
    d.text(cx, cy + 27 * S + 66, ['(screen up; below it: the Core2\'s red buttons,', 'or the CoreS3\'s camera with its red circle)'], 11, 'middle', fill=C['note'])
    # back view
    S2, bx, by = 3.0, 380, 215
    P = frame_back(d, bx, by, S2)
    d.poly([P(*p) for p in [(4, 12.3), (-4, 10.8), (-4, -10.8), (4, -12.3)]], C['steel'], C['steel_s'], 1)
    for y in (JY, -JY):
        d.circ(*P(0, y), 2.6 * S2, '#a7afb7', C['steel_s'], 1)
    for (x, y), lab, col in ((CORE2[0], 'M3 × 18', C['blue']), (CORE2[1], 'M3 × 22', C['red'])):
        px, py = P(x, y)
        d.circ(px, py, 2.75 * S2, '#9aa3ab', '#4f575e', 1.4)
        d.circ(px, py, 1.2 * S2, '#4f575e', 'none', 0)
        ty = by - 31 * S2 - 10 if y > 0 else by + 31 * S2 + 22
        d.text(px, ty, lab, 14, 'middle', 'bold', col)
    d.text(bx, by + 31 * S2 + 50, 'Back: the same screws, mirrored', 12, 'middle', 'bold')
    d.text(bx, by + 31 * S2 + 66, '(frame face that lies on the panel)', 11, 'middle', fill=C['note'])
    # screws to scale
    s, x0 = 5, 548
    for k, (L, col, lab) in enumerate(((18, C['blue'], 'M3 × 18: top-left (front)'), (22, C['red'], 'M3 × 22: bottom-right (front)'))):
        y = 140 + k * 70
        d.rect(x0, y - 2.75 * s, 1.65 * s, 5.5 * s, '#9aa3ab', '#4f575e', 1.2, rx=3)
        d.rect(x0 + 1.65 * s, y - 1.5 * s, L * s, 3 * s, C['steel'], '#4f575e', 1)
        for t in range(int(L / 0.5)):
            xx = x0 + 1.65 * s + t * 0.5 * s + 3
            if xx < x0 + 1.65 * s + L * s - 2:
                d.line(xx, y - 1.5 * s, xx + 2, y + 1.5 * s, '#7d858c', 0.7)
        d.text(x0, y - 2.75 * s - 8, lab, 12, 'start', 'bold', col)
    d.text(x0, 258, '(both drawn to the same scale)', 10, 'start', fill=C['note'])
    d.text(x0, 300, ['Tighten gently, snug only.', '', 'The heads must sit fully in', 'their recesses (6.2 mm wide,',
                     '2 mm deep): the back of the', 'frame lies flat on the panel.'], 12, 'start', lh=16)
    d.save('asm_8_core2_screws.svg')


# ---------------------------------------------------------------- step 10: rods + panel
def step10():
    d = D(760, 580, 'Step 10: Threaded rods into the inserts, then into the panel',
          'Two #6-32 × 3/4" rods, Loctite 243, two #6-32 serrated flange nuts (18-8 stainless).')
    U = 23.65 * math.sqrt(2)                 # rods at +-33.45 mm along the frame diagonal

    def rod(X, Y, u, S):
        d.rect(X(6.35), Y(u + 2.7), 6.35 * S, 5.4 * S, 'url(#knurl)', C['brass_s'], 1.1)
        d.rect(X(6.6), Y(u + 1.75), 19.05 * S, 3.5 * S, C['steel'], C['steel_s'], 1.1)
        d.rect(X(6.35), Y(u + 1.75), 6.35 * S, 3.5 * S, C['loc'], '#1d4fa8', 0.8, extra='opacity="0.85"')
        n = int(19.05 / 0.8)
        for t in range(n):
            xx = X(6.6) + 2 + t * 0.8 * S
            if xx < X(-12.45) - 2 and not (X(6.35) <= xx <= X(0)):
                d.line(xx, Y(u + 1.75), xx + 0.5 * S, Y(u - 1.75), '#7d858c', 0.7)
        d.rect(X(-3), Y(u + 5.5), 0.8 * S, 11 * S, '#a7afb7', C['steel_s'], 1)
        d.rect(X(-3.8), Y(u + 4.0), 2.8 * S, 8.0 * S, '#a7afb7', C['steel_s'], 1.1)

    # overview, pilot on the left
    S, x0, cy = 4, 190, 270
    X = lambda z: x0 - z * S
    Y = lambda u: cy - u * S
    for a, b in ((48, U + 1.9), (U - 1.9, 29), (-29, -U + 1.9), (-U - 1.9, -48)):
        d.rect(X(0), Y(a), 3 * S, (a - b) * S, 'url(#hatch)', C['frame_s'], 1)
    d.rect(X(8.8), Y(42), 8.8 * S, 84 * S, C['frame'], C['frame_s'], 1.2, rx=3)
    d.rect(X(22.8), Y(37), 14 * S, 74 * S, C['core'], '#111', 1.4, rx=4 * S)
    d.rect(X(1.2), Y(12.3), 7.2 * S, 24.6 * S, C['steel'], C['steel_s'], 1.1)
    for u in (U, -U):
        rod(X, Y, u, S)
    d.text(X(15.8), cy - 4, ['Core2', 'or', 'CoreS3'], 11, 'middle', 'bold', '#ddd')
    d.text(X(4.4), Y(42) - 8, 'Frame', 12, 'middle', 'bold')
    d.text(X(-1.5), Y(48) - 8, 'Panel', 12, 'middle', 'bold')
    d.line(X(22.8) - 8, Y(46), X(22.8) - 44, Y(46), '#888', 1.5, 'end')
    d.text(X(22.8) - 8, Y(46) - 8, 'pilot side', 11, 'end', fill=C['note'])
    d.text(X(-6.5) + 2, cy - 4, ['DA-15: harness', 'plugs in here'], 11, 'start', fill=C['note'])
    d.line(X(-1.5) + 6, Y(29) - 4, X(-1.5) + 40, Y(22), '#555', 1)
    d.text(X(-1.5) + 42, Y(22) + 4, ['2-1/4" instrument', 'hole'], 11, 'start', fill=C['note'])
    d.circ(X(-2), Y(U), 46, 'none', C['blue'], 1.5, 'stroke-dasharray="5 4"')
    d.line(X(-2) + 46, Y(U), 395, Y(U), C['blue'], 1.5, dash='5 4')

    # detail of the upper rod
    s, xd, yd = 11, 570, 190
    Xd = lambda z: xd - z * s
    Yd = lambda v: yd - v * s
    d.rect(395, 80, 355, 250, 'none', C['blue'], 1.2, rx=6)
    d.path(f'M{Xd(7.2):.1f},{Yd(-8.5):.1f} L{Xd(7.2):.1f},{Yd(8.5):.1f} L{Xd(0):.1f},{Yd(8.5):.1f} L{Xd(0):.1f},{Yd(2.25):.1f} '
           f'L{Xd(6.6):.1f},{Yd(2.25):.1f} L{Xd(6.6):.1f},{Yd(-2.25):.1f} L{Xd(0):.1f},{Yd(-2.25):.1f} L{Xd(0):.1f},{Yd(-8.5):.1f} Z',
           'url(#hatch)', C['frame_s'], 1.2)
    for a, b in ((8.5, 1.9), (-1.9, -8.5)):
        d.rect(Xd(0), Yd(a), 3 * s, (a - b) * s, 'url(#hatch)', C['frame_s'], 1.2)
    rod(Xd, Yd, 0, s)
    d.text(Xd(3.6), Yd(8.5) - 8, 'Frame', 12, 'middle', 'bold')
    d.text(Xd(-1.5), Yd(8.5) - 8, 'Panel', 12, 'middle', 'bold')
    d.line(Xd(3.2), Yd(-1.2), Xd(3.2), Yd(-9.4), C['loc'], 1.2)
    d.text(Xd(3.2), Yd(-9.4) + 15, 'Loctite 243 here', 12, 'middle', 'bold', C['loc'])
    d.line(Xd(6.9), Yd(0), Xd(7.6), Yd(3.4), '#555', 1)
    d.text(402, Yd(3.8), ['rod stops', 'at the thin', 'wall'], 11, 'start', fill=C['note'])
    d.line(Xd(-5.2), Yd(4.0), Xd(-6), Yd(6.6), '#555', 1)
    d.text(Xd(-6) + 2, Yd(6.6) - 4, 'flange nut', 12, 'start')
    d.line(Xd(-10), Yd(-1.75), Xd(-10), Yd(-5.4), '#555', 1)
    d.text(Xd(-10), Yd(-5.4) + 14, '#6-32 × 3/4"', 12, 'middle')

    d.text(30, 492, ['1. One drop of Loctite 243 on the end of each rod. Screw it into the insert by hand until it stops.',
                     '    Don\'t force it: only a thin wall closes the insert hole. Let the Loctite cure.',
                     '2. Put the unit on the front of the panel: rods through the two instrument mounting holes, DA-15',
                     '    through the instrument hole. A flange nut on each rod behind the panel, snug.'],
           12, 'start', lh=18)
    d.save('asm_10_rods_panel.svg')


for f in (sides, step1, step2, step3, step4, meter, step5, step6, step7, step8, step10):
    f()
print('ok')
