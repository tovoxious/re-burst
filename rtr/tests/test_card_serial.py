# SPDX-License-Identifier: GPL-3.0-or-later
"""card_serial.py on a made-up card header and system file."""
import struct
import sys
from pathlib import Path

import pytest

sys.path.insert(0, str(Path(__file__).resolve().parents[1] / "tools"))
import card_serial  # noqa: E402

WANTED = 0x0123456789ABCDEF


def system_file():
    gci = bytearray(card_serial.SYSTEM_SIZE)
    gci[8:18] = b"PSO_SYSTEM"
    struct.pack_into(">Q", gci, card_serial.SERIAL_AT, WANTED)
    return bytes(gci)


def test_the_card_takes_the_saves_serial(tmp_path):
    image = bytes(range(256)) * 64
    (tmp_path / "system.gci").write_bytes(system_file())
    (tmp_path / "card.raw").write_bytes(image)
    paths = [str(tmp_path / name) for name in ("system.gci", "card.raw", "new.raw")]
    card_serial.main(paths)
    new = (tmp_path / "new.raw").read_bytes()
    assert card_serial.serial(new) == WANTED
    assert new[8:0x1FC] == image[8:0x1FC] and new[0x200:] == image[0x200:]
    total = sum(struct.unpack_from(">254H", new)) & 0xFFFF
    assert struct.unpack_from(">H", new, 0x1FC)[0] == total
    with pytest.raises(SystemExit, match="exists"):
        card_serial.main(paths)


def test_another_file_is_refused():
    with pytest.raises(SystemExit, match="PSO_SYSTEM"):
        card_serial.system_serial(bytes(card_serial.SYSTEM_SIZE))
