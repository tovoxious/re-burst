# SPDX-License-Identifier: GPL-3.0-or-later
"""compare_report.py on a tiny made-up disc and report."""
import json
import struct
import sys
from pathlib import Path

import pytest

sys.path.insert(0, str(Path(__file__).resolve().parents[1] / "tools"))
import compare_report  # noqa: E402

ITEMS = {"weapons": [{"code": "000100", "name": "Saber", "atp_min": 40, "atp_max": 55}],
         "tools": [{"code": "030200", "name": "Disk:Foie"}], "frames": [], "barriers": [], "units": [], "mags": []}


@pytest.fixture
def case(tmp_path):
    files = tmp_path / "source/files"
    files.mkdir(parents=True)
    stats = b"".join(struct.pack("<8HffIiI", i, 0, 0, i + 1000, 0, 0, 0, 0, 0, 0, 0, i + 5, 0) for i in range(384))
    (files / "BattleParamEntry.dat").write_bytes(stats)
    head, body = b"", b""
    for i, name in enumerate(f"ItemRT{d}{s}.rel" for d in "nhvu" for s in range(10)):
        head += name.encode().ljust(0x20, b"\0") + struct.pack(">II", 1 + i, 0x160) + bytes(8)
        body += bytes([i, 1, 2, 3] * 88).ljust(0x800, b"\0")
    (files / "itemrt.gsl").write_bytes(head.ljust(0x800, b"\0") + body)
    (tmp_path / "gamedata.json").write_text(json.dumps(ITEMS))
    lines = ["weapon\t000100\tname\tSaber", "weapon\t000100\tatp_min\t40", "weapon\t000100\tatp_max\t55",
             "tool\t030200\tname\tDisk:"]
    for i in range(384):
        at = f"enemy\t{i // 96}:{i % 96}"
        lines += [f"{at}\thp\t{i + 1000}", f"{at}\tatp\t{i}", f"{at}\texp\t{i + 5}"]
    for i in range(40):
        for enemy in range(1, 88):
            at = f"drop\t{i // 10}:{i % 10}:{enemy}"
            lines += [f"{at}\titem\t010203", f"{at}\tchance\t{i}"]

    def run(change=lambda lines: lines):
        report = tmp_path / "report.tsv"
        report.write_text("\n".join(change([*lines, "end\t0\tcomplete\t1"])) + "\n")
        return compare_report.main([str(report), str(tmp_path / "gamedata.json"), str(tmp_path / "source")])
    return run


def test_the_same_data_has_no_differences(case, capsys):
    assert case() == 0
    assert "0 differences" in capsys.readouterr().out


@pytest.mark.parametrize("old, new", [("\tSaber", "\tSabre"), ("atp_max\t55", "atp_max\t56"), ("3:95\texp\t388", "3:95\texp\t0"),
                                      ("3:9:87\tchance\t39", "3:9:87\tchance\t38")])
def test_one_changed_value_is_one_difference(case, capsys, old, new):
    assert case(lambda lines: [line.replace(old, new) for line in lines]) == 1
    assert "\n1 differences" in capsys.readouterr().out


def test_a_missing_line_is_a_difference(case):
    assert case(lambda lines: lines[1:]) == 1


def test_an_unfinished_report_is_refused(case):
    with pytest.raises(SystemExit, match="complete"):
        case(lambda lines: lines[:-1])
