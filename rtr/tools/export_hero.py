# SPDX-License-Identifier: GPL-3.0-or-later
"""Write importer/rtr_shapes.txt: the hero's crisp edges, kept piece and hands, from the picture test.

    python export_hero.py <folder of grip2.py> <folder of rtr_model_corners' outputs> <importer/rtr_shapes.txt>

Crisp edges are pairs of corner numbers; the hands are our own sculpted shapes. No game data goes into the file. The
hands take their colour from the skin on the game's own sheet for them, so they follow the character's skin tone."""
import sys
from pathlib import Path

import numpy as np

tools, corners, out = map(Path, (*sys.argv[1:4], "")[:3])
sys.path[:0] = [str(tools)]
from grip2 import (  # noqa: E402
    BADGE, COMP, REST, SHARP, SHX, bindpose, build2, closed, hero_m, part, relaxed, weapon, wrapped)

# Spots of the 128 x 128 sheet, in texels: plain skin, skin in shade, and the lightest skin, for the nails. On every
# one of the class's sheets the way from the first to each of the others is skin alone.
LIGHT, SHADE, NAIL = (np.array(p) / 128 for p in ((30.5, 113.5), (33.5, 109.0), (25.5, 116.5)))


# The hair's crown is a flat-topped box that the beret does not cover at the back: its corners' new places, in the
# head's own space, make it a round one that runs on into the long hair.
# How far under the fringe its lining lies: its inside shows from her left, and was lit as bright as its outside; it is lit as
# facing the ground instead.
LINING = 0.03
CROWN = {9: (-.93, 1.44, -.74), 11: (-.92, .86, -1.04), 13: (.15, .20, -1.78), 24: (.60, .50, -.02),
         25: (.80, .45, -.66), 26: (.90, 1.14, -.82), 27: (.00, .92, -1.56), 28: (.01, 1.66, -1.26),
         29: (.92, 1.08, .18), 30: (.40, 2.00, -.45), 31: (.46, 1.95, .40), 32: (-.36, 1.98, -.50),
         33: (-.62, 1.88, .01), 34: (.84, .15, -1.30)}
# The beret's back, in by so much: rounded, it would reach out past the back of the head.
BERET = {0: .20, 10: .20, 11: .24, 25: .32, 26: .32, 27: .08, 33: .32, 34: .08}
# The bare ear, out by so much, as the rounded hair is fuller there than the flat one it stood out of.
EAR = {13: .22, 14: .24, 15: .12, 16: .10, 17: .22, 18: .20}

# The sides of the orange shoulder pads face down a little and were lit by the corners they shared with the tops; with crisp
# edges they are not, so the corner in the middle of each lights them as if they leaned up by so much.
PADS, PAD_LIGHT = (155, 148), 0.5


def kit(name):
    data = (corners / f"{name}.corners").read_bytes()
    n, faces = np.frombuffer(data, "<u4", 2)
    return np.frombuffer(data, "<f4", n * 3, 8).reshape(-1, 3), np.frombuffer(data, "<u4", faces * 3, 8 + n * 12)


def numbers(name, points):
    """The kit's number for each of the picture test's corners."""
    at, _ = kit(name)
    d = np.linalg.norm(points[:, None] - at[None], axis=2)
    assert len(at) == len(points) and d.min(1).max() < 0.01, (name, len(at), len(points), d.min(1).max())
    n = d.argmin(1)
    assert len(set(n.tolist())) == len(n)
    return n


def crisp(edges, n):
    pairs = sorted(tuple(sorted((int(n[a]), int(n[b])))) for a, b in edges)
    lines = [" ".join(f"{a} {b}" for a, b in pairs[i:i + 12]) for i in range(0, len(pairs), 12)]
    return [f"crisp {line}" for line in lines]


def swap(corner, hand, right):
    points, normals, faces, flat = hand.P, hand.N, hand.F, hand.U
    if right:
        points, normals, faces, flat = points * [-1, 1, 1] + SHX, normals * [-1, 1, 1], faces[:, ::-1], flat[:, ::-1]
    uv = np.zeros((len(points), 2))
    uv[faces.reshape(-1)] = flat.reshape(-1, 2)
    shade = np.clip((uv[:, :1] - 0.02) / 0.62, 0, 1)
    coords = np.where(uv[:, 1:] > 0.5, NAIL, LIGHT + shade * (SHADE - LIGHT))
    lines = [f"swap {corner} {len(points)} {len(faces)}"]
    for p, n, t in zip(points, normals, coords):
        lines.append("v " + " ".join(f"{x:.4f}" for x in (*p, *n)) + " " + " ".join(f"{x:.5f}" for x in t))
    lines += ["f " + " ".join(map(str, f)) for f in faces.tolist()]
    return lines


if __name__ == "__main__":
    body = numbers("plLbdy00", REST.P)
    dropped = {int(v) for c in (4, 5, 7) for v in REST.F[COMP[c]].reshape(-1)}
    pose = bindpose(569, 0)
    models = hero_m(pose)
    grip = build2(*wrapped(closed(weapon(5, pose[48]), models, 5, -1, "handgun")))
    free = build2(*relaxed())
    first = [int(body[REST.F[COMP[c]][0][0]]) for c in (4, 5, 7)]
    text = ["# Return to Ragol's shapes for the models importer/rtr_models.txt rounds off, written by",
            "# rtr/tools/export_hero.py. Below each model's name: crisp, the edges that stay crisp, as pairs of corner",
            "# numbers; move, a corner put elsewhere, and how far; line, a corner of a surface whose inside is seen, and",
            "# how far in its lining lies and what it is lit as facing;",
            "# flat, a corner of a piece that is not rounded off, and its size; swap, a corner of a piece that",
            "# another takes the place of, and the counts of its vertices (v: place, normal, texture coordinates) and",
            "# triangles (f); fur, its length, layers, how often the hairs' picture repeats and the way it lies, and hair,",
            "# corners and their share of that length, by rtr/tools/export_fur.py; skin, a corner whose texture coordinates",
            "# slide, and by how much; light, a corner whose triangles are lit as if they leaned some way, and which;",
            "# blunt, a corner that is rounded off though it is a pointed one.",
            "# sl_ninja_smooth says what each does. The hands are our own shapes.",
            "model plLbdy00.nj"]
    text += crisp([e for e in SHARP if not set(e) & dropped], body)
    text += [f"light {body[i]} 0 {PAD_LIGHT} 0" for i in PADS]
    text.append(f"flat {first[2]} 1.13")
    text += swap(first[0], free, False) + swap(first[1], grip, True)
    _, cap = part("plLcap01")
    text += ["model plLcap01.nj", *crisp(BADGE, numbers("plLcap01", cap.P))]
    n = numbers("plLcap01", cap.P)
    text += [f"move {n[i]} 0 0 {z:.4f}" for i, z in BERET.items()]
    _, hair = part("plLhai01")
    n = numbers("plLhai01", hair.P)
    text.append("model plLhai01.nj")
    text += [f"move {n[i]} " + " ".join(f"{x:.4f}" for x in np.array(to) - hair.P[i]) for i, to in CROWN.items()]
    text.append(f"line {n[35]} {LINING} 0 -1 0")
    n = numbers("plLhed00", part("plLhed00")[1].P)
    text += ["model plLhed00.nj", *(f"move {n[i]} {x:.4f} 0 0" for i, x in EAR.items())]
    # The fur after the hero is export_fur.py's.
    kept = out.read_text(encoding="ascii").splitlines() if out.exists() else []
    text += kept[next((i for i, line in enumerate(kept) if line.startswith("model re8_b_")), len(kept)):]
    out.write_text("\n".join(text) + "\n", encoding="ascii", newline="\n")
    print("crisp", len(SHARP), "hands", len(free.F), len(grip.F), "triangles;", out.stat().st_size, "bytes")
