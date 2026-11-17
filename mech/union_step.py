# SPDX-FileCopyrightText: 2026 Sven Gruenitz
# SPDX-License-Identifier: GPL-3.0-or-later
"""Merge the stacked bodies of a stepgen STEP into one printable solid.

stepgen.py writes each layer, wall and post as its own body. This fuses them,
merges the coplanar faces at the seams, checks the result and writes
<name>_print.step and <name>_print.stl next to the input.

Needs build123d, in its own environment (git-ignored):
  python3 -m venv mech/.venv && mech/.venv/bin/pip install build123d
  mech/.venv/bin/python mech/union_step.py mech/Core2_Panel_Adapter_rev20.step
The generators call it at the end (print_files() below runs it in that environment).
--top-fillet R rounds the outer edge of the top face (the frame's outer top edge) by R mm.
"""
import os
import subprocess
import sys

HERE = os.path.dirname(os.path.abspath(__file__))
VENV_PY = os.path.join(HERE, ".venv", "bin", "python")


def union(src, top_fillet=0.0):
    from build123d import import_step, export_step, export_stl

    solids = import_step(src).solids()
    if not solids:
        sys.exit(f"{src}: no solids")
    total = sum(s.volume for s in solids)
    largest = max(s.volume for s in solids)
    fused = solids[0].fuse(*solids[1:]).clean() if len(solids) > 1 else solids[0]
    out = fused.solids()

    # Checks: one valid solid, no volume lost beyond the overlaps between bodies
    problems = []
    if len(out) != 1:
        problems.append(f"{len(out)} separate solids after the union (bodies don't touch)")
    if not fused.is_valid:
        problems.append("result is not a valid solid")
    vol = sum(s.volume for s in out)
    if not (largest <= vol <= total + 1e-6):
        problems.append(f"volume {vol:.1f} outside {largest:.1f}..{total:.1f} mm3")
    if problems:
        sys.exit(f"{src}: NOT written:\n  " + "\n  ".join(problems))

    solid = out[0]
    note = ""
    if top_fillet > 0:
        solid, note = fillet_top(solid, top_fillet)
    stem = os.path.splitext(src)[0] + "_print"
    solid.label = os.path.basename(stem)
    export_step(solid, stem + ".step")
    export_stl(solid, stem + ".stl", tolerance=0.01, angular_tolerance=0.1)
    bb = solid.bounding_box()
    print(f"{os.path.basename(src)}: {len(solids)} bodies -> 1 solid, {solid.volume / 1000:.2f} cm3 "
          f"(overlaps {(total - vol):.1f} mm3), {bb.size.X:.1f} x {bb.size.Y:.1f} x {bb.size.Z:.1f} mm, "
          f"{len(solid.faces())} faces{note} -> {os.path.basename(stem)}.step / .stl")


def fillet_top(solid, r):
    """Fillet the outer boundary of the topmost face (the frame's outer top edge)."""
    from build123d import Axis, GeomType

    zmax = solid.bounding_box().max.Z
    tops = [f for f in solid.faces() if f.geom_type == GeomType.PLANE
            and abs(f.center().Z - zmax) < 1e-6 and abs(f.normal_at().Z - 1) < 1e-6]
    if not tops:
        sys.exit("top fillet: no flat top face")
    top = max(tops, key=lambda f: f.area)               # the frame ring, not small islands
    edges = top.outer_wire().edges()
    before = solid.volume
    out = solid.fillet(r, edges)
    if len(out.solids()) != 1 or not out.is_valid or not (0 < before - out.volume < before * 0.05):
        sys.exit(f"top fillet r{r}: result failed the checks, nothing written")
    return out, f", top outer edge fillet r{r:g} ({len(edges)} edges, -{before - out.volume:.1f} mm3)"


def print_files(step_path, top_fillet=0.0):
    """Called by the generators (any Python): runs union() in mech/.venv if it exists."""
    if not os.path.exists(VENV_PY):
        print("print files skipped: no mech/.venv (python3 -m venv mech/.venv && mech/.venv/bin/pip install build123d)")
        return
    sys.stdout.flush()                                    # keep the generator's own lines first
    args = [VENV_PY, os.path.abspath(__file__), step_path]
    if top_fillet > 0:
        args += ["--top-fillet", str(top_fillet)]
    subprocess.run(args, check=True)


if __name__ == "__main__":
    import argparse
    ap = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    ap.add_argument("step", nargs="+")
    ap.add_argument("--top-fillet", type=float, default=0.0, metavar="R", help="outer top edge fillet radius, mm")
    a = ap.parse_args()
    for path in a.step:
        union(path, a.top_fillet)
