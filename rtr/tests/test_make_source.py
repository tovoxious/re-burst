# SPDX-License-Identifier: GPL-3.0-or-later
"""make_source.py on two tiny made-up discs."""
import struct
import sys
from pathlib import Path

import pytest

sys.path.insert(0, str(Path(__file__).resolve().parents[1] / "tools"))
import make_source  # noqa: E402

DATA_FILES = list(make_source.DATA_FILES)
OTHERS = ["PsoV3.dol", "Quest/q001.dat", "same.bin"]
ORIGINAL = {name: f"original {name}".encode() for name in DATA_FILES + OTHERS}
RTR = {name: f"RtR's {name}, longer".encode() for name in DATA_FILES + OTHERS}


def disc(path, files):
    """A disc image with files, one folder deep at most, and the five system areas."""
    entries, names, blobs = [], b"", []
    data_at = 0x4000
    folders = sorted({n.split("/")[0] for n in files if "/" in n})
    flat = [(n, None) for n in files if "/" not in n]
    index = 1

    def name_of(text):
        nonlocal names
        at = len(names)
        names += text.encode() + b"\0"
        return at

    def add(name, content):
        nonlocal data_at, index
        entries.append(struct.pack(">III", name_of(name), data_at, len(content)))
        blobs.append((data_at, content))
        data_at += (len(content) + 31) // 32 * 32
        index += 1

    for name, _ in flat:
        add(name, files[name])
    for folder in folders:
        inside = [n for n in files if n.startswith(folder + "/")]
        entries.append(struct.pack(">III", 1 << 24 | name_of(folder), 0, index + 1 + len(inside)))
        index += 1
        for name in inside:
            add(name.split("/")[1], files[name])
    table = struct.pack(">III", 1 << 24, 0, index) + b"".join(entries) + names

    image = bytearray(data_at)
    image[0:8] = b"GPOE8P\x00\x02"
    image[0x1C:0x20] = bytes.fromhex("C2339F3D")
    image[0x420:0x42C] = struct.pack(">III", 0x3000, 0x3800, len(table))
    image[0x2440:0x2460] = b"2004/01/01".ljust(16, b"\0") + struct.pack(">IIII", 0, 0x40, 0x20, 0)
    dol = bytearray(0x140)
    struct.pack_into(">I", dol, 0x00, 0x100)
    struct.pack_into(">I", dol, 0x90, 0x40)
    image[0x3000:0x3140] = dol
    image[0x3800:0x3800 + len(table)] = table
    for at, content in blobs:
        image[at:at + len(content)] = content
    path.write_bytes(image)
    return path


def make(tmp_path, changed, drop=(), rtr_extra=None):
    original = disc(tmp_path / "original.iso", ORIGINAL)
    files = {n: (RTR if n in changed else ORIGINAL).get(n, b"new") for n in [*ORIGINAL, *changed] if n not in drop}
    files.update(rtr_extra or {})
    rtr = disc(tmp_path / "rtr.iso", files)
    out = tmp_path / "out"
    make_source.main(["--original", str(original), "--rtr", str(rtr), "--out", str(out)])
    return out


def test_takes_the_19_files_and_keeps_the_original_program(tmp_path):
    assert len(DATA_FILES) == 19
    out = make(tmp_path, changed=DATA_FILES + ["PsoV3.dol"])
    for name in DATA_FILES:
        assert (out / "files" / name).read_bytes() == RTR[name]
    for name in OTHERS:
        assert (out / "files" / name).read_bytes() == ORIGINAL[name]


def test_writes_the_system_files(tmp_path):
    out = make(tmp_path, changed=DATA_FILES)
    assert (out / "sys/boot.bin").read_bytes()[:8] == b"GPOE8P\x00\x02"
    assert (out / "sys/boot.bin").stat().st_size == 0x440
    assert (out / "sys/bi2.bin").stat().st_size == 0x2000
    assert (out / "sys/apploader.img").stat().st_size == 0x20 + 0x40 + 0x20
    assert (out / "sys/main.dol").stat().st_size == 0x140
    assert (out / "sys/fst.bin").exists()


def test_refuses_a_change_it_does_not_know(tmp_path):
    with pytest.raises(SystemExit, match="same.bin"):
        make(tmp_path, changed=DATA_FILES + ["same.bin"])
    assert not (tmp_path / "out").exists()


def test_refuses_a_file_only_rtr_has(tmp_path):
    with pytest.raises(SystemExit, match="Extra.rel"):
        make(tmp_path, changed=DATA_FILES, rtr_extra={"Extra.rel": b"x"})
    assert not (tmp_path / "out").exists()


def test_refuses_a_missing_file(tmp_path):
    with pytest.raises(SystemExit, match="Quest/q001.dat"):
        make(tmp_path, changed=DATA_FILES, drop=["Quest/q001.dat"])


def test_refuses_a_data_file_rtr_did_not_change(tmp_path):
    with pytest.raises(SystemExit, match="ItemPMT.prs"):
        make(tmp_path, changed=[n for n in DATA_FILES if n != "ItemPMT.prs"])


def test_refuses_an_output_folder_that_exists(tmp_path):
    (tmp_path / "out").mkdir()
    (tmp_path / "out/mine.txt").write_text("keep")
    with pytest.raises(SystemExit, match="exists"):
        make(tmp_path, changed=DATA_FILES)
    assert (tmp_path / "out/mine.txt").read_text() == "keep"
