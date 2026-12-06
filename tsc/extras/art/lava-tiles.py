#!/usr/bin/env python3
"""Regenerate the lower lava frames from Crabmaster's shipped surface art."""

import math
from pathlib import Path
import struct
import subprocess
import zlib

ART = Path(__file__).resolve().parents[2] / "data/pixmaps/lava/red"
SIZE = 256


def save_png(path, data):
    def chunk(tag, payload):
        return (struct.pack(">I", len(payload)) + tag + payload
                + struct.pack(">I", zlib.crc32(tag + payload)))

    stride = SIZE * 4
    rows = (b"\x00" + data[i:i + stride] for i in range(0, len(data), stride))
    header = struct.pack(">IIBBBBB", SIZE, SIZE, 8, 6, 0, 0, 0)
    path.write_bytes(b"\x89PNG\r\n\x1a\n" + chunk(b"IHDR", header)
                     + chunk(b"IDAT", zlib.compress(b"".join(rows), 9))
                     + chunk(b"IEND", b""))


def lower_frame(surface, frame, bottom=False):
    output = bytearray()
    phase = (frame - 1) * math.tau / 6
    for y in range(SIZE):
        depth = y / (SIZE - 1)
        # Both ends of the middle match the surface's bottom row exactly.
        flow = 0 if y in (0, SIZE - 1) else math.sin(depth * math.pi) ** 2
        for x in range(SIZE):
            horizontal_phase = x * math.tau / SIZE
            ribbon = math.sin(horizontal_phase * 2 + phase + depth * 6)
            shift = round(flow * (12 * ribbon + 7 * math.sin(phase)))
            source_x = (x + shift) % SIZE
            source_y = SIZE - 1 - round(flow * (31 + 16 * ribbon))
            i = (source_y * SIZE + source_x) * 4
            r, g, b, alpha = surface[i:i + 4]
            if bottom:
                edge = 0.58 + 0.08 * math.sin(3 * horizontal_phase + phase)
                cooled = max(0, (depth - edge) / (1 - edge)) ** 1.5
                r = round(r + (113 - r) * cooled)
                g = round(g + (32 - g) * cooled)
                b = round(b + (18 - b) * cooled)
            output.extend((r, g, b, alpha if y == 0 or (not bottom and y == SIZE - 1) else 255))
    return output


for index in range(1, 7):
    original = subprocess.check_output([
        "ffmpeg", "-v", "error", "-i", str(ART / f"red_{index}.png"),
        "-f", "rawvideo", "-pix_fmt", "rgba", "-threads", "1", "-"
    ])
    assert len(original) == SIZE * SIZE * 4
    for style in ("middle", "bottom"):
        save_png(ART / f"{style}_{index}.png", lower_frame(original, index, style == "bottom"))
