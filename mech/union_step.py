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
"""
import os
import subprocess
import sys

HERE = os.path.dirname(os.path.abspath(__file__))
VENV_PY = os.path.join(HERE, ".venv", "bin", "python")


def union(src):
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
    stem = os.path.splitext(src)[0] + "_print"
    solid.label = os.path.basename(stem)
    export_step(solid, stem + ".step")
    export_stl(solid, stem + ".stl", tolerance=0.01, angular_tolerance=0.1)
    bb = solid.bounding_box()
    print(f"{os.path.basename(src)}: {len(solids)} bodies -> 1 solid, {vol / 1000:.2f} cm3 "
          f"(overlaps {(total - vol):.1f} mm3), {bb.size.X:.1f} x {bb.size.Y:.1f} x {bb.size.Z:.1f} mm, "
          f"{len(solid.faces())} faces -> {os.path.basename(stem)}.step / .stl")


def print_files(step_path):
    """Called by the generators (any Python): runs union() in mech/.venv if it exists."""
    if not os.path.exists(VENV_PY):
        print("print files skipped: no mech/.venv (python3 -m venv mech/.venv && mech/.venv/bin/pip install build123d)")
        return
    sys.stdout.flush()                                    # keep the generator's own lines first
    subprocess.run([VENV_PY, os.path.abspath(__file__), step_path], check=True)


if __name__ == "__main__":
    if len(sys.argv) < 2:
        sys.exit(__doc__)
    for path in sys.argv[1:]:
        union(path)
