# SPDX-FileCopyrightText: 2026 Sven Gruenitz
# SPDX-License-Identifier: GPL-3.0-or-later
"""Minimal exact-B-rep STEP (AP214) writer for extruded profiles (lines + arcs + circles),
plus the M5 Core2 avionics mount concept geometry. Units: mm. +Z = toward pilot."""
import math, datetime, sys

class Step:
    def __init__(self):
        self.ents = []
        self.edge_uses = {}  # edge id -> list of (face, orient)
    def add(self, s):
        self.ents.append(s); return len(self.ents)
    def pt(self, x, y, z): return self.add(f"CARTESIAN_POINT('',({x:.6f},{y:.6f},{z:.6f}))")
    def dir(self, x, y, z):
        n = math.sqrt(x*x+y*y+z*z); return self.add(f"DIRECTION('',({x/n:.9f},{y/n:.9f},{z/n:.9f}))")
    def ax(self, p, z, x): return self.add(f"AXIS2_PLACEMENT_3D('',#{self.pt(*p)},#{self.dir(*z)},#{self.dir(*x)})")
    def vertex(self, p): return self.add(f"VERTEX_POINT('',#{self.pt(*p)})")
    def line(self, a, b):
        d = [b[i]-a[i] for i in range(3)]; L = math.sqrt(sum(c*c for c in d))
        v = self.add(f"VECTOR('',#{self.dir(*d)},{L:.6f})")
        return self.add(f"LINE('',#{self.pt(*a)},#{v})")
    def circle(self, c, r): return self.add(f"CIRCLE('',#{self.ax(c,(0,0,1),(1,0,0))},{r:.6f})")
    def edge(self, v0, v1, curve, sense): return self.add(f"EDGE_CURVE('',#{v0},#{v1},#{curve},{'.T.' if sense else '.F.'})")
    def face(self, loops, surf, sense):
        """loops: list of lists of (edge_id, orient); first is outer bound."""
        bounds = []
        fid_placeholder = len(self.ents) + 1
        for i, lp in enumerate(loops):
            oes = []
            for e, o in lp:
                oes.append(self.add(f"ORIENTED_EDGE('',*,*,#{e},{'.T.' if o else '.F.'})"))
            el = self.add("EDGE_LOOP('',(" + ",".join(f"#{x}" for x in oes) + "))")
            kind = "FACE_OUTER_BOUND" if i == 0 else "FACE_BOUND"
            bounds.append(self.add(f"{kind}('',#{el},.T.)"))
        f = self.add(f"ADVANCED_FACE('',(" + ",".join(f"#{b}" for b in bounds) + f"),#{surf},{'.T.' if sense else '.F.'})")
        for lp in loops:
            for e, o in lp:
                self.edge_uses.setdefault(e, []).append((f, o))
        return f

# ---------- profile segments ----------
# ('L', p0, p1) ; ('A', c, r, p0, p1, ccw) ; ('C', c, r, ccw)
def seg_start(s):
    return s[1] if s[0] == 'L' else (s[3] if s[0] == 'A' else (s[1][0]+s[2], s[1][1]))

def extrude(st, name, outer, holes, z0, z1):
    loops = [outer] + holes
    # per loop: create bottom/top vertices at segment starts, bottom/top edges, vertical edges
    side_faces = []; top_loops = []; bot_loops = []
    for lp in loops:
        n = len(lp)
        starts = [seg_start(s) for s in lp]
        vb = [st.vertex((p[0], p[1], z0)) for p in starts]
        vt = [st.vertex((p[0], p[1], z1)) for p in starts]
        vert = [st.edge(vb[i], vt[i], st.line((starts[i][0], starts[i][1], z0), (starts[i][0], starts[i][1], z1)), True) for i in range(n)]
        eb, et = [], []
        for i, s in enumerate(lp):
            j = (i + 1) % n
            if s[0] == 'L':
                a, b = s[1], s[2]
                eb.append(st.edge(vb[i], vb[j], st.line((a[0], a[1], z0), (b[0], b[1], z0)), True))
                et.append(st.edge(vt[i], vt[j], st.line((a[0], a[1], z1), (b[0], b[1], z1)), True))
            else:
                c, r = s[1], s[2]; ccw = s[5] if s[0] == 'A' else s[3]
                eb.append(st.edge(vb[i], vb[j], st.circle((c[0], c[1], z0), r), ccw))
                et.append(st.edge(vt[i], vt[j], st.circle((c[0], c[1], z1), r), ccw))
        for i, s in enumerate(lp):
            j = (i + 1) % n
            if s[0] == 'L':
                a, b = s[1], s[2]
                d = (b[0]-a[0], b[1]-a[1]); nrm = (d[1], -d[0], 0)  # right of direction = outward
                surf = st.add(f"PLANE('',#{st.ax((a[0], a[1], z0), nrm, (d[0], d[1], 0))})")
                sense = True
            else:
                c, r = s[1], s[2]; ccw = s[5] if s[0] == 'A' else s[3]
                surf = st.add(f"CYLINDRICAL_SURFACE('',#{st.ax((c[0], c[1], z0), (0, 0, 1), (1, 0, 0))},{r:.6f})")
                sense = ccw  # convex (ccw) -> normal outward along cylinder normal
            side_faces.append(st.face([[(eb[i], True), (vert[j], True), (et[i], False), (vert[i], False)]], surf, sense))
        top_loops.append([(e, True) for e in et])
        bot_loops.append([(e, False) for e in reversed(eb)])
    ptop = st.add(f"PLANE('',#{st.ax((0, 0, z1), (0, 0, 1), (1, 0, 0))})")
    pbot = st.add(f"PLANE('',#{st.ax((0, 0, z0), (0, 0, 1), (1, 0, 0))})")
    ft = st.face(top_loops, ptop, True)
    fb = st.face(bot_loops, pbot, False)
    faces = side_faces + [ft, fb]
    shell = st.add("CLOSED_SHELL('',(" + ",".join(f"#{f}" for f in faces) + "))")
    return st.add(f"MANIFOLD_SOLID_BREP('{name}',#{shell})")

# ---------- profile builders (outer = CCW, holes = CW) ----------
def circle(cx, cy, r, ccw=True): return [('C', (cx, cy), r, ccw)]

def rrect(w, h, r, cx=0, cy=0, ccw=True):
    x0, x1, y0, y1 = cx-w/2, cx+w/2, cy-h/2, cy+h/2
    segs = [
        ('L', (x0+r, y0), (x1-r, y0)), ('A', (x1-r, y0+r), r, (x1-r, y0), (x1, y0+r), True),
        ('L', (x1, y0+r), (x1, y1-r)), ('A', (x1-r, y1-r), r, (x1, y1-r), (x1-r, y1), True),
        ('L', (x1-r, y1), (x0+r, y1)), ('A', (x0+r, y1-r), r, (x0+r, y1), (x0, y1-r), True),
        ('L', (x0, y1-r), (x0, y0+r)), ('A', (x0+r, y0+r), r, (x0, y0+r), (x0+r, y0), True)]
    return segs if ccw else reverse(segs)

def poly(pts, ccw=True):
    segs = [('L', pts[i], pts[(i+1) % len(pts)]) for i in range(len(pts))]
    return segs if ccw else reverse(segs)

def reverse(segs):
    out = []
    for s in reversed(segs):
        if s[0] == 'L': out.append(('L', s[2], s[1]))
        elif s[0] == 'A': out.append(('A', s[1], s[2], s[4], s[3], not s[5]))
        else: out.append(('C', s[1], s[2], not s[3]))
    return out

def P(r, a): return (r*math.cos(a), r*math.sin(a))

def notched_disc(R, boss_angles, bc, rn):
    """Disc radius R with concave circular notches (radius rn) around boss centres at radius bc."""
    x = (R*R - rn*rn + bc*bc) / (2*bc); phi = math.atan2(math.sqrt(R*R - x*x), x)
    angs = sorted(boss_angles); segs = []
    for k, t in enumerate(angs):
        c = P(bc, t); a0 = P(R, t - phi); a1 = P(R, t + phi)
        segs.append(('A', c, rn, a0, a1, False))                 # notch, concave (CW about boss)
        tn = angs[(k+1) % len(angs)] + (2*math.pi if k == len(angs)-1 else 0)
        segs.append(('A', (0, 0), R, a1, P(R, tn - phi), True))  # rim arc
    return segs

def sector(ri, ro, a0, a1):
    return [('A', (0, 0), ro, P(ro, a0), P(ro, a1), True), ('L', P(ro, a1), P(ri, a1)),
            ('A', (0, 0), ri, P(ri, a1), P(ri, a0), False), ('L', P(ri, a0), P(ro, a0))]

def hexagon(cx, cy, af):
    rc = af / math.sqrt(3)
    return poly([(cx + rc*math.cos(math.radians(30+60*i)), cy + rc*math.sin(math.radians(30+60*i))) for i in range(6)])

# ---------- design parameters ----------
# Front view (screen facing you, upright): +X right, +Y up, +Z toward pilot. Panel front face at Z=0.
# Architecture v7: PCBA lives inside the bezel in front of the panel (M5-module style);
# only the DA-15 and its hex standoffs pass through the 2-1/4" hole.
D = math.radians
S = 23.65                       # panel 2-1/4" instrument screw pattern half-spacing (47.3 sq)
C2 = 26.5 - 4.35                # Core2 M3 screw half-spacing: 53 mm backplate, 4.35 mm centre-to-edge (caliper)
JY = 16.66                      # DA-15 jackscrew half-spacing (33.32); connector vertical, centred
CUT_X0, CUT_X1, CUT_HY = 26.5-4-6.3, 26.5-4, 39.6/2   # M-Bus cutout: 6.3 wide, 4 mm from right edge (39 + 0.6 clearance)
HX = (CUT_X0+CUT_X1)/2          # header centreline x
stud_pts = [(S, S), (-S, -S)]               # bezel-to-panel studs: top-right, bottom-left
c2_pts = [(-C2, C2), (C2, -C2)]             # Core2 M3 flat-heads: top-left, bottom-right
# Z stack
Z_BP0, Z_BP1 = 0.0, 1.5         # back plate
Z_PCB0, Z_PCB1 = 2.5, 4.1       # PCBA (DA-15 flange 1 mm sits between back plate and PCB)
Z_FW0, Z_FW1 = 5.1, 6.1         # front wall (1 mm clearance above PCB front)
Z_PAD1 = 7.1                    # locating pad top = Core2 recess floor (pad 1 mm = stock backplate thickness)

cutout = rrect(6.3, 39.6, 0.8, HX, 0, ccw=False)
c2_holes = [circle(x, y, 1.7, False) for x, y in c2_pts]

bodies = []  # (name, outer, holes, z0, z1, group)
# --- printed part A: front shell (union these in Shapr3D) ---
bodies.append(("Front shell frame", rrect(62, 62, 5), [rrect(54, 54, 4, ccw=False)], Z_BP1, Z_FW0, 'print'))
bodies.append(("Front shell wall", rrect(62, 62, 5), [cutout] + c2_holes, Z_FW0, Z_FW1, 'print'))
bodies.append(("Front shell Core2 pad", rrect(52.8, 52.8, 4), [cutout] + c2_holes, Z_FW1, Z_PAD1, 'print'))
for i, (x, y) in enumerate(stud_pts):
    bodies.append((f"Front shell stud boss {i+1}", circle(x, y, 3.5), [circle(x, y, 1.6, False)], Z_BP1, Z_FW0, 'print'))
for i, (x, y) in enumerate(c2_pts):
    bodies.append((f"Front shell PCB clamp boss {i+1}", circle(x, y, 3.0), [circle(x, y, 1.7, False)], Z_PCB1, Z_FW0, 'print'))
# --- printed part B: back plate (union these) ---
dcut = poly([(-5.4, 13.7), (5.4, 12.2), (5.4, -12.2), (-5.4, -13.7)])  # listed clockwise
win = rrect(14, 28, 2, -15, 0, ccw=False)                              # back-side component pocket, inside panel hole
bodies.append(("Back plate", rrect(62, 62, 5),
               [dcut, circle(0, JY, 1.6, False), circle(0, -JY, 1.6, False), win] + c2_holes
               + [circle(x, y, 1.9, False) for x, y in stud_pts], Z_BP0, Z_BP1, 'print'))
for i, (x, y) in enumerate(c2_pts):
    bodies.append((f"Back plate PCB spacer {i+1}", circle(x, y, 3.0), [circle(x, y, 1.7, False)], Z_BP1, Z_PCB0, 'print'))
# --- PCB outline: 52 sq, holes for Core2 screws, square notches clearing the stud bosses ---
R4 = 4.0
pcb = [('L', (-19.6, -26), (26-R4, -26)), ('A', (26-R4, -26+R4), R4, (26-R4, -26), (26, -26+R4), True),
       ('L', (26, -26+R4), (26, 19.8)), ('L', (26, 19.8), (19.6, 19.8)), ('L', (19.6, 19.8), (19.6, 26)),
       ('L', (19.6, 26), (-26+R4, 26)), ('A', (-26+R4, 26-R4), R4, (-26+R4, 26), (-26, 26-R4), True),
       ('L', (-26, 26-R4), (-26, -19.8)), ('L', (-26, -19.8), (-19.6, -19.8)), ('L', (-19.6, -19.8), (-19.6, -26))]
bodies.append(("PCBA outline 1.6mm", pcb, c2_holes, Z_PCB0, Z_PCB1, 'pcb'))
# --- reference geometry ---
bodies.append(("REF panel 3mm", rrect(110, 100, 4),
               [circle(0, 0, 29, False)] + [circle(x, y, 1.75, False) for x in (S, -S) for y in (S, -S)], -3, 0, 'ref'))
bodies.append(("REF Core2 back rim", rrect(54, 54, 6), [rrect(53, 53, 4.2, ccw=False)], Z_FW1, Z_PAD1, 'ref'))
bodies.append(("REF Core2 body", rrect(54, 54, 6), [], Z_PAD1, Z_PAD1 + 13, 'ref'))
bodies.append(("REF M-Bus male header", poly([(HX-2.5, -19.5), (HX+2.5, -19.5), (HX+2.5, 19.5), (HX-2.5, 19.5)]), [], Z_PCB1, Z_PAD1, 'ref'))
bodies.append(("REF DA-15 flange", poly([(-6.25, -19.55), (6.25, -19.55), (6.25, 19.55), (-6.25, 19.55)]),
               [circle(0, JY, 1.6, False), circle(0, -JY, 1.6, False)], Z_BP1, Z_PCB0, 'ref'))
bodies.append(("REF DA-15 shell", poly([(-4.2, -12.5), (4.2, -11), (4.2, 11), (-4.2, 12.5)]), [], Z_BP1 - 6.0, Z_BP1, 'ref'))
for i, y in enumerate([JY, -JY]):
    bodies.append((f"REF DA-15 hex standoff {i+1}", hexagon(0, y, 4.76), [circle(0, y, 1.3, False)], -4.8, 0, 'ref'))

# ---------- sanity checks ----------
def signed_area(segs, n=24):
    pts = []
    for s in segs:
        if s[0] == 'L': pts += [s[1]]
        elif s[0] == 'C':
            c, r, ccw = s[1], s[2], s[3]
            pts += [P(r, (1 if ccw else -1)*2*math.pi*k/n) for k in range(n)]; pts = [(p[0]+c[0], p[1]+c[1]) for p in pts]
        else:
            c, r, p0, p1, ccw = s[1], s[2], s[3], s[4], s[5]
            t0 = math.atan2(p0[1]-c[1], p0[0]-c[0]); t1 = math.atan2(p1[1]-c[1], p1[0]-c[0])
            if ccw:
                while t1 <= t0: t1 += 2*math.pi
            else:
                while t1 >= t0: t1 -= 2*math.pi
            pts += [(c[0]+r*math.cos(t0+(t1-t0)*k/n), c[1]+r*math.sin(t0+(t1-t0)*k/n)) for k in range(n)]
    return 0.5*sum(pts[i][0]*pts[(i+1) % len(pts)][1]-pts[(i+1) % len(pts)][0]*pts[i][1] for i in range(len(pts)))

def check_profile(name, outer, holes):
    errs = []
    if signed_area(outer) <= 0: errs.append("outer not CCW")
    for h in holes:
        if signed_area(h) >= 0: errs.append("hole not CW")
    for lp in [outer] + holes:
        for i, s in enumerate(lp):
            nxt = lp[(i+1) % len(lp)]
            end = s[2] if s[0] == 'L' else (s[4] if s[0] == 'A' else seg_start(s))
            st_ = seg_start(nxt)
            if math.dist(end, st_) > 1e-6: errs.append(f"gap at seg {i}: {end} vs {st_}")
            if s[0] == 'A':
                for p in (s[3], s[4]):
                    if abs(math.dist(p, s[1]) - s[2]) > 1e-6: errs.append(f"arc pt off radius seg {i}")
    return errs

def write(out, sel, pname):
    st = Step()
    breps = []; bad = False
    for name, outer, holes, z0, z1, grp in sel:
        e = check_profile(name, outer, holes)
        if e: print("PROFILE ERROR", name, e); bad = True
        breps.append(extrude(st, name, outer, holes, z0, z1))
    # topology: every edge used exactly twice with opposite orientation
    for e, uses in st.edge_uses.items():
        if len(uses) != 2 or uses[0][1] == uses[1][1]:
            print("TOPOLOGY ERROR edge", e, uses); bad = True
    if bad: raise SystemExit(1)
    # header/context
    u_len = st.add("( LENGTH_UNIT() NAMED_UNIT(*) SI_UNIT(.MILLI.,.METRE.) )")
    u_ang = st.add("( NAMED_UNIT(*) PLANE_ANGLE_UNIT() SI_UNIT($,.RADIAN.) )")
    u_sol = st.add("( NAMED_UNIT(*) SI_UNIT($,.STERADIAN.) SOLID_ANGLE_UNIT() )")
    unc = st.add(f"UNCERTAINTY_MEASURE_WITH_UNIT(LENGTH_MEASURE(1.E-06),#{u_len},'distance_accuracy_value','confusion accuracy')")
    ctx = st.add(f"( GEOMETRIC_REPRESENTATION_CONTEXT(3) GLOBAL_UNCERTAINTY_ASSIGNED_CONTEXT((#{unc})) GLOBAL_UNIT_ASSIGNED_CONTEXT((#{u_len},#{u_ang},#{u_sol})) REPRESENTATION_CONTEXT('Context #1','3D Context with UNIT and UNCERTAINTY') )")
    origin = st.ax((0, 0, 0), (0, 0, 1), (1, 0, 0))
    rep = st.add(f"ADVANCED_BREP_SHAPE_REPRESENTATION('{pname}',(" + ",".join(f"#{b}" for b in [origin] + breps) + f"),#{ctx})")
    ac = st.add("APPLICATION_CONTEXT('core data for automotive mechanical design processes')")
    st.add(f"APPLICATION_PROTOCOL_DEFINITION('international standard','automotive_design',2000,#{ac})")
    pc = st.add(f"PRODUCT_CONTEXT('',#{ac},'mechanical')")
    prod = st.add(f"PRODUCT('{pname.replace(' ','_')}','{pname}','rev 7',(#{pc}))")
    st.add(f"PRODUCT_RELATED_PRODUCT_CATEGORY('part',$,(#{prod}))")
    pdf = st.add(f"PRODUCT_DEFINITION_FORMATION('','',#{prod})")
    pdc = st.add(f"PRODUCT_DEFINITION_CONTEXT('part definition',#{ac},'design')")
    pd = st.add(f"PRODUCT_DEFINITION('design','',#{pdf},#{pdc})")
    pds = st.add(f"PRODUCT_DEFINITION_SHAPE('','',#{pd})")
    st.add(f"SHAPE_DEFINITION_REPRESENTATION(#{pds},#{rep})")
    now = datetime.datetime(2026, 10, 25, 16, 50).strftime('%Y-%m-%dT%H:%M:%S')
    with open(out, 'w') as f:
        f.write(f"ISO-10303-21;\nHEADER;\nFILE_DESCRIPTION(('{pname}'),'2;1');\n")
        f.write(f"FILE_NAME('{out.split('/')[-1]}','{now}',(''),(''),'','','');\n")
        f.write("FILE_SCHEMA(('AUTOMOTIVE_DESIGN { 1 0 10303 214 1 1 1 1 }'));\nENDSEC;\nDATA;\n")
        for i, e in enumerate(st.ents, 1): f.write(f"#{i}={e};\n")
        f.write("ENDSEC;\nEND-ISO-10303-21;\n")
    print(f"OK {out}: {len(sel)} bodies, {len(st.ents)} entities, {len(st.edge_uses)} edges")

if __name__ == '__main__':
    pref = tuple(sys.argv[2].split(',')) if len(sys.argv) > 2 else ('',)
    write(sys.argv[1], [b for b in bodies if b[0].startswith(pref)], sys.argv[3] if len(sys.argv) > 3 else 'M5 Core2 avionics mount')
