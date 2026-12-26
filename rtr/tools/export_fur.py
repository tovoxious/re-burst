# SPDX-License-Identifier: GPL-3.0-or-later
"""Write the fur of the Booma, the Gobooma and the Gigobooma into importer/rtr_shapes.txt, from the picture test.

    python export_fur.py <folder of fur7.py> <folder of rtr_model_corners' outputs> <importer/rtr_shapes.txt>

Each model's part is a skin line for each corner of the crest whose texture coordinates slide, a blunt line for
its top, a fur line, its length, layers, how often the hairs' picture repeats and the way it lies, and the
corners that have fur, each with its share of the length. Everything else in the file stays. No game data goes in."""
import sys
from pathlib import Path

import numpy as np

tools, corners, out = map(Path, sys.argv[1:4])
sys.path[:0] = [str(tools)]
from fur7 import LAY, LAYERS, LENGTH, NAMES, SKIN, TILE_, TIP, all_lengths  # noqa: E402


def around(faces, points):
    """The places next to each corner."""
    out = [set() for _ in points]
    for f in faces.tolist():
        for k in range(3):
            out[f[k]] |= {tuple(np.round(points[n], 1).tolist()) for n in (f[k - 1], f[k - 2])}
    return out


if __name__ == "__main__":
    text = out.read_text(encoding="ascii").splitlines()
    for name in NAMES:
        head = f"model {name}"
        if head in text:
            start = text.index(head)
            end = next((i for i in range(start + 1, len(text)) if text[i].startswith("model ")), len(text))
            del text[start:end]
        mesh, share = all_lengths(name)
        data = (corners / f"{Path(name).stem}.corners").read_bytes()
        count = int(np.frombuffer(data, "<u4", 1)[0])
        at = np.frombuffer(data, "<f4", count * 3, 8).reshape(-1, 3)
        # The kit's corners and the picture test's are the same places. Where two share one (the hand in the sleeve of the
        # forearm), each is the one with the same neighbours; where that leaves a doubt, the barer.
        tri = np.frombuffer(data, "<u4", int(np.frombuffer(data, "<u4", 1, 4)[0]) * 3, 8 + count * 12).reshape(-1, 3)
        d = np.linalg.norm(at[:, None] - mesh.P[None], axis=2)
        assert d.min(1).max() < 0.02 and d.min(0).max() < 0.02, (name, d.min(1).max(), d.min(0).max())
        ours, theirs = around(tri, at), around(mesh.F, mesh.P)
        hairs, skins = [], []
        for i in range(count):
            same = np.flatnonzero(d[i] < 0.02)
            alike = [len(ours[i] & theirs[k]) / max(len(ours[i] | theirs[k]), 1) for k in same]
            least = min(float(share[k]) for k, a in zip(same, alike) if a == max(alike))
            if len(same) > 1:
                print(f"  {i} is one of {same.tolist()}:", [round(a, 2) for a in alike], share[same].tolist(), "->", least)
            by = {SKIN[name].get(int(k), (0, 0)) for k in same}
            assert len(by) == 1, (name, i, by)
            if any(slide := by.pop()):
                skins.append(f"skin {i} {slide[0] / 256:.6f} {slide[1] / 256:.6f}")
            if least > 0:
                hairs.append((i, least))
        assert len(skins) == len(SKIN[name])
        if name in TIP:
            top = np.flatnonzero(d[:, TIP[name]] < 0.02)
            assert len(top) == 1
            skins.append(f"blunt {top[0]}")
        text += [head, *skins, f"fur {LENGTH} {LAYERS} {TILE_} " + " ".join(map(str, LAY))]
        text += ["hair " + " ".join(f"{i} {s:g}" for i, s in hairs[n:n + 12]) for n in range(0, len(hairs), 12)]
        print(name, count, "corners,", len(hairs), "with fur")
    out.write_text("\n".join(text) + "\n", encoding="ascii", newline="\n")
