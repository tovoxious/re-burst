# SPDX-License-Identifier: GPL-3.0-or-later
"""Write the Booma of the picture test, posed and rounded off, for rtr_smooth_check to compare with the kit's.

    python smooth_reference.py <folder of nj.py and smooth.py> <unpacked bm_ene_re8_b_beast.bml> <output folder>

The output holds data made from the game's files: keep it out of the repository (build/ref)."""
import struct
import sys
from pathlib import Path

tools, booma, out = map(Path, sys.argv[1:4])
sys.path[:0] = [str(tools)]
import smooth as s  # noqa: E402

FRAMES = [("walk_bm1_s_wala_body.njm", 8), ("walk_bm1_s_wala_body.njm", 20), (sys.argv[4], int(sys.argv[5]))]
out.mkdir(parents=True, exist_ok=True)
data = (booma / "re8_b_beast_wola_body.nj").read_bytes()
model = s.Model(data, ">")
start, size = s.chunk(data, b"NJCM")
(out / "model.bin").write_bytes(data[start:start + size])
for n, (name, frame) in enumerate(FRAMES):
    count, pose = s.motion(model, booma / name, frame)
    # The kit's rest pose decides which corners meet, so both round the same surface.
    done = s.keep(s.base(model, *model.skin(model.mats(pose))), 2, 4, 0.7)
    rows = []
    for i, bone in enumerate(model.bones):
        p = pose.get(i, {})
        rows += [*p.get("pos", bone["pos"]), *p.get("ang", bone["ang"])]
    blob = struct.pack("<II", len(model.bones), len(done.P)) + struct.pack(f"<{len(rows)}d", *rows)
    (out / f"pose{n}.bin").write_bytes(blob + done.P.astype("<f8").tobytes())
    print(name, "frame", frame, "of", count, ":", len(done.P), "points,", len(done.F), "triangles")
