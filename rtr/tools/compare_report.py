# SPDX-License-Identifier: GPL-3.0-or-later
"""Compares the running game's report (--rtr-report) with data read from the disc without the game.

Names and ATP come from return-to-ragol's gamedata.json; enemy stats and drops from the disc's own files. Exits 1 when
anything differs, or when either side has something the other lacks.
"""
import argparse
import json
import struct
import sys
from pathlib import Path

SECTIONS = {"weapons": "weapon", "frames": "armor", "barriers": "armor", "units": "unit", "mags": "mag", "tools": "tool"}
SECTOR = 0x800


def expected_items(gamedata):
    out = {}
    for section, kind in SECTIONS.items():
        for item in gamedata[section]:
            # A disk's record is named "Disk:" for all techniques; the technique's own name is added on the screen.
            name = "Disk:" if item["code"].startswith("0302") else item["name"]
            out[kind, item["code"], "name"] = name
            if kind == "weapon":
                out[kind, item["code"], "atp_min"] = str(item["atp_min"])
                out[kind, item["code"], "atp_max"] = str(item["atp_max"])
    return out


def expected_enemies(data):
    out = {}
    for difficulty in range(4):
        for slot in range(96):
            at = (difficulty * 96 + slot) * 0x24
            atp, _mst, _evp, hp = struct.unpack_from("<4H", data, at)
            exp = struct.unpack_from("<i", data, at + 0x1C)[0]
            key = f"{difficulty}:{slot}"
            out.update({("enemy", key, "hp"): str(hp), ("enemy", key, "atp"): str(atp), ("enemy", key, "exp"): str(exp)})
    return out


def archive(data):
    files, at = {}, 0
    while data[at:at + 0x20].strip(b"\0"):
        sector, size = struct.unpack_from(">II", data, at + 0x20)
        files[data[at:at + 0x20].split(b"\0")[0].decode()] = data[sector * SECTOR:sector * SECTOR + size]
        at += 0x30
    return files


def expected_drops(data):
    members, out = archive(data), {}
    for difficulty, letter in enumerate("nhvu"):
        for section in range(10):
            table = members[f"ItemRT{letter}{section}.rel"]
            for enemy in range(1, 88):
                chance, *item = table[enemy * 4:enemy * 4 + 4]
                key = f"{difficulty}:{section}:{enemy}"
                out["drop", key, "item"] = bytes(item).hex().upper()
                out["drop", key, "chance"] = str(chance)
    return out


def read_report(path):
    out = {}
    for line in path.read_bytes().decode("latin-1").splitlines():
        kind, key, field, value = line.split("\t")
        out[kind, key, field] = value.lstrip()
    if out.pop(("end", "0", "complete"), None) != "1":
        raise SystemExit(f"{path}: not a complete report")
    return out


def main(arguments=None):
    parser = argparse.ArgumentParser(description=__doc__.splitlines()[0])
    parser.add_argument("report", type=Path)
    parser.add_argument("gamedata", type=Path)
    parser.add_argument("source", type=Path, help="the folder make_source.py wrote")
    options = parser.parse_args(arguments)
    expected = expected_items(json.loads(options.gamedata.read_text(encoding="utf-8")))
    expected |= expected_enemies((options.source / "files/BattleParamEntry.dat").read_bytes())
    expected |= expected_drops((options.source / "files/itemrt.gsl").read_bytes())
    got = read_report(options.report)
    wrong = [(k, expected.get(k), got.get(k)) for k in sorted(expected.keys() | got.keys()) if expected.get(k) != got.get(k)]
    for key, want, have in wrong[:25]:
        print("\t".join(key), "disc", repr(want), "game", repr(have))
    kinds = {kind: sum(k[0] == kind for k in expected) for kind in dict.fromkeys(k[0] for k in expected)}
    print("compared", ", ".join(f"{n} {kind}" for kind, n in kinds.items()))
    print(f"{len(wrong)} differences")
    return 1 if wrong else 0


if __name__ == "__main__":
    sys.exit(main())
