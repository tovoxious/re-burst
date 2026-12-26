# SPDX-License-Identifier: GPL-3.0-or-later
"""Gives a memory card image the serial number its PSO system file names.

PSO ties a save to its card's serial number. sl-card makes a card with a new serial from loose GCI files, so the game
then takes the save as another card's and closes. Export that card as an image, run this on it, and import the image.
"""
import argparse
import struct
from pathlib import Path

SERIAL_AT = 0x2198  # in the PSO_SYSTEM .gci, big-endian
SYSTEM_SIZE = 24640
HEADER_SUMS = 0x1FC


def serial(header):
    a, b, c, d = struct.unpack_from(">4Q", header)
    return a ^ b ^ c ^ d


def with_serial(image, wanted):
    """The image with both words of its first eight bytes changed so that CARDGetSerialNo gives `wanted`."""
    out = bytearray(image)
    first = struct.unpack_from(">Q", out)[0]
    struct.pack_into(">Q", out, 0, first ^ serial(out) ^ wanted)
    words = struct.unpack_from(f">{HEADER_SUMS // 2}H", out)
    total = sum(words) & 0xFFFF
    inverse = sum(w ^ 0xFFFF for w in words) & 0xFFFF
    struct.pack_into(">2H", out, HEADER_SUMS, 0 if total == 0xFFFF else total, 0 if inverse == 0xFFFF else inverse)
    return bytes(out)


def system_serial(gci):
    if len(gci) != SYSTEM_SIZE or gci[8:18] != b"PSO_SYSTEM":
        raise SystemExit("not a PSO_SYSTEM .gci file")
    return struct.unpack_from(">Q", gci, SERIAL_AT)[0]


def main(arguments=None):
    parser = argparse.ArgumentParser(description=__doc__.splitlines()[0])
    parser.add_argument("system", type=Path, help="the PSO_SYSTEM .gci file, only read")
    parser.add_argument("image", type=Path, help="the card image, only read")
    parser.add_argument("out", type=Path, help="the new image")
    options = parser.parse_args(arguments)
    if options.out.exists():
        raise SystemExit(f"{options.out} exists")
    options.out.write_bytes(with_serial(options.image.read_bytes(), system_serial(options.system.read_bytes())))


if __name__ == "__main__":
    main()
