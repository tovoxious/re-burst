# SPDX-License-Identifier: GPL-3.0-or-later
"""Makes the folder preburst-import reads for Return to Ragol: the original disc's files with RtR's 19 data files.

The game's program, PsoV3.dol, stays the original's: the PC game is compiled from source, so RtR's program changes come
in as overrides, and the importer takes only two fonts from that file, which RtR does not change.

Reads both images and never writes to them. Writes nothing when a disc is not what it expects.
"""
import argparse
import os
import shutil
import struct
import tempfile
from pathlib import Path, PurePosixPath

LANGUAGES = ("English", "French", "German", "Japanese", "Spanish")
DATA_FILES = (
    "BattleParamEntry.dat", "BattleParamEntry_lab.dat", "BattleParamEntry_lab_on.dat", "BattleParamEntry_on.dat",
    "ItemPMT.prs", "JudgeItem.rel", "ToolRandom.rel", "itempt.gsl", "itemrt.gsl",
    *(f"Text{language}.{half}" for language in LANGUAGES for half in ("pr2", "pr3")),
)
PROGRAM = "PsoV3.dol"
DISC_ID = b"GPOE8P\x00\x02"  # the ID, disc 0, revision 2
CHUNK = 8 << 20


class Disc:
    def __init__(self, path):
        self.path = path
        self.file = open(path, "rb")
        head = self.read(0, 0x440)
        if head[:8] != DISC_ID:
            raise SystemExit(f"{path}: not GPOE8P, disc 0, revision 2")
        dol, table_at, table_size = struct.unpack(">III", head[0x420:0x42C])
        self.table = self.read(table_at, table_size)
        self.files = self.walk()
        code, trailer = struct.unpack(">II", self.read(0x2440 + 0x14, 8))
        dol_head = self.read(dol, 0x100)
        starts, sizes = struct.unpack(">18I", dol_head[:0x48]), struct.unpack(">18I", dol_head[0x90:0xD8])
        self.system = {
            "boot.bin": (0, 0x440),
            "bi2.bin": (0x440, 0x2000),
            "apploader.img": (0x2440, 0x20 + code + trailer),
            "main.dol": (dol, max(start + size for start, size in zip(starts, sizes) if size)),
            "fst.bin": (table_at, table_size),
        }

    def read(self, at, size):
        self.file.seek(at)
        data = self.file.read(size)
        if len(data) != size:
            raise SystemExit(f"{self.path}: ends too early, a damaged image")
        return data

    def walk(self):
        """{path: (offset, size)}, folders joined with '/'."""
        count = struct.unpack(">I", self.table[8:12])[0]
        names = self.table[count * 12:]
        found, folders = {}, [(count, "")]
        for index in range(1, count):
            kind_name, a, b = struct.unpack(">III", self.table[index * 12:index * 12 + 12])
            while index >= folders[-1][0]:
                folders.pop()
            at = kind_name & 0xFFFFFF
            name = names[at:names.index(b"\0", at)].decode("ascii")
            if name in ("", ".", "..") or set(name) & set('/\\:'):
                raise SystemExit(f"{self.path}: a file with the bad name {name!r}")
            path = folders[-1][1] + name
            if kind_name >> 24:
                folders.append((b, path + "/"))
            else:
                found[path] = (a, b)
        return found

    def chunks(self, where):
        at, left = where
        while left:
            data = self.read(at, min(CHUNK, left))
            yield data
            at, left = at + len(data), left - len(data)


def same(a, b, path):
    return a.files[path][1] == b.files[path][1] and all(
        x == y for x, y in zip(a.chunks(a.files[path]), b.chunks(b.files[path])))


def check(original, rtr):
    """Raises SystemExit unless RtR differs from the original in exactly the data files, and the program if at all."""
    wrong = [f"{p}: only on the RtR disc" for p in sorted(rtr.files.keys() - original.files.keys())]
    wrong += [f"{p}: missing from the RtR disc" for p in sorted(original.files.keys() - rtr.files.keys())]
    for path in sorted(original.files.keys() & rtr.files.keys()):
        if path == PROGRAM:
            continue
        changed = not same(original, rtr, path)
        if changed and path not in DATA_FILES:
            wrong.append(f"{path}: changed, and not one of the {len(DATA_FILES)} files known to change")
        elif not changed and path in DATA_FILES:
            wrong.append(f"{path}: the same as on the original disc, so this is not a whole RtR disc")
    if wrong:
        raise SystemExit("not the RtR disc this tool knows, nothing written:\n  " + "\n  ".join(wrong))


def write(original, rtr, out):
    def save(path, disc, where):
        path.parent.mkdir(parents=True, exist_ok=True)
        with open(path, "wb") as file:
            for data in disc.chunks(where):
                file.write(data)

    out.parent.mkdir(parents=True, exist_ok=True)
    work = Path(tempfile.mkdtemp(prefix=out.name + "-", dir=out.parent))
    try:
        for name, where in original.system.items():
            save(work / "sys" / name, original, where)
        for path in original.files:
            disc = rtr if path in DATA_FILES else original
            save(work / "files" / PurePosixPath(path), disc, disc.files[path])
        os.rename(work, out)
    except BaseException:
        shutil.rmtree(work)
        raise


def main(arguments=None):
    parser = argparse.ArgumentParser(description=__doc__.splitlines()[0])
    for name in ("original", "rtr", "out"):
        parser.add_argument("--" + name, required=True, type=Path)
    options = parser.parse_args(arguments)
    if options.out.exists():
        raise SystemExit(f"{options.out} exists: name a new folder")
    original, rtr = Disc(options.original), Disc(options.rtr)
    check(original, rtr)
    write(original, rtr, options.out)
    print(f"{options.out}: {len(original.files)} files, {len(DATA_FILES)} of them RtR's")


if __name__ == "__main__":
    main()
