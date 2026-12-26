# SPDX-License-Identifier: GPL-3.0-or-later
"""Write the hero's body of the picture test, posed and rounded off, and its head,
hair and beret at rest, for rtr_smooth_check to compare with the kit's.

    python hero_reference.py <folder of grip2.py> <output folder>

The output holds data made from the game's files: keep it out of the repository (build/ref)."""
import struct
import sys
from pathlib import Path

import numpy as np

tools, out = map(Path, sys.argv[1:3])
sys.path[:0] = [str(tools)]
from export_hero import BERET, CROWN, EAR, LINING  # noqa: E402
from grip2 import BADGE, H, Model, bindpose, body, build2, closed, hero_m, part, place, relaxed, smooth_sharp, weapon, wrapped  # noqa: E402
from hero2 import pose  # noqa: E402
from hero5 import comps  # noqa: E402
from nj import chunk  # noqa: E402

POSES = [(264, 0), (416, 9), (569, 0)]  # standing, running with a handgun, holding it
root, out = out, out / "plLbdy00.nj"
out.mkdir(parents=True, exist_ok=True)
data = (H / "plLbdy00.nj").read_bytes()
model = Model(data, ">")
start, size = chunk(data, b"NJCM")
(out / "model.bin").write_bytes(data[start:start + size])
grip_pose = bindpose(569, 0)
free = build2(*relaxed())
grip = build2(*wrapped(closed(weapon(5, grip_pose[48]), hero_m(grip_pose), 5, -1)))
for n, (number, frame) in enumerate(POSES):
    count, at = pose(number, frame)
    parts = hero_m(model.mats(at))
    whole = body(parts)
    points = np.vstack([whole[0].P[np.unique(whole[0].F)], whole[4].P[np.unique(whole[4].F)], place(free, parts, 4, 1).P,
                        place(grip, parts, 5, -1).P])
    rows = []
    for i, bone in enumerate(model.bones):
        p = at.get(i, {})
        rows += [*p.get("pos", bone["pos"]), *p.get("ang", bone["ang"])]
    blob = struct.pack("<II", len(model.bones), len(points)) + struct.pack(f"<{len(rows)}d", *rows)
    (out / f"pose{n}.bin").write_bytes(blob + points.astype("<f8").tobytes())
    print("motion", number, "frame", frame, "of", count, ":", len(points), "points")

for name, crisp in (("plLhed00", set()), ("plLhai01", set()), ("plLcap01", BADGE)):
    out = root / f"{name}.nj"
    out.mkdir(exist_ok=True)
    data = (H / f"{name}.nj").read_bytes()
    start, size = chunk(data, b"NJCM")
    (out / "model.bin").write_bytes(data[start:start + size])
    model, mesh = part(name)
    for i, to in CROWN.items() if name == "plLhai01" else ():
        mesh.P[i] = to
    for i, x in EAR.items() if name == "plLhed00" else ():
        mesh.P[i][0] += x
    for i, z in BERET.items() if name == "plLcap01" else ():
        mesh.P[i][2] += z
    rounded = smooth_sharp(mesh, crisp)
    points = rounded.P
    if name == "plLhai01":
        fringe = next(c for c in comps(mesh.F) if 35 in mesh.F[c])
        own = np.unique(rounded.F[np.concatenate([np.arange(16 * f, 16 * f + 16) for f in fringe])])
        points = np.vstack([points, points[own] - LINING * rounded.N[own]])
    rows = [x for bone in model.bones for x in (*bone["pos"], *bone["ang"])]
    blob = struct.pack("<II", len(model.bones), len(points)) + struct.pack(f"<{len(rows)}d", *rows)
    for n in range(3):
        (out / f"pose{n}.bin").write_bytes(blob + points.astype("<f8").tobytes())
    print(name, len(points), "points")
