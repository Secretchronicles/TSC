#!/usr/bin/env python3
"""Render Bonus Grove from its original note score (requires FFmpeg)."""

from array import array
import math
from pathlib import Path
import subprocess
import sys
import tempfile
import wave

RATE = 44100
BEAT = RATE // 2  # 120 beats per minute.
MELODY = (
    (74, 78, 81, None, 78, 76, 74, None),
    (71, 74, 79, None, 78, 74, 71, None),
    (73, 76, 81, 83, 81, 76, 73, None),
    (74, 78, 81, None, 86, 81, 78, None),
    (78, 81, 83, None, 85, 83, 81, 78),
    (79, 83, 86, None, 83, 81, 79, None),
    (76, 81, 85, None, 83, 81, 76, 73),
    (74, None, 78, 76, 74, None, None, None),
    (81, 78, 74, None, 76, 78, 81, None),
    (79, 74, 71, None, 74, 78, 79, None),
    (81, 85, 83, 81, 76, None, 73, None),
    (74, 78, 81, 86, 88, 86, 81, None),
    (86, 83, 81, 78, 76, 78, 81, None),
    (83, 79, 74, 71, 74, 79, 83, None),
    (85, 81, 76, 73, 76, 81, 85, None),
    (86, None, 81, 78, 76, None, 74, None),
)
CHORDS = (
    (38, 62, 66, 69),  # D
    (43, 59, 62, 67),  # G
    (45, 61, 64, 69),  # A
    (38, 62, 66, 69),  # D
    (47, 59, 62, 66),  # B minor
    (43, 59, 62, 67),  # G
    (45, 61, 64, 69),  # A
    (38, 62, 66, 69),  # D
)


def pluck(mix, start, note, duration, volume, brightness):
    frequency = 440 * 2 ** ((note - 69) / 12)
    length = round(duration * RATE)
    for index in range(length):
        time = index / RATE
        attack = min(1.0, time / 0.008)
        envelope = attack * (1 - index / length) ** 2
        phase = math.tau * frequency * time
        overtone = brightness * math.exp(-7 * time) * math.sin(2 * phase)
        mix[(start + index) % len(mix)] += volume * envelope * (math.sin(phase) + overtone)


def compose():
    mix = [0.0] * (len(MELODY) * 4 * BEAT)
    for bar, melody in enumerate(MELODY):
        start = bar * 4 * BEAT
        bass, first, second, third = CHORDS[bar % len(CHORDS)]
        for beat, note in enumerate((bass, bass + 12, bass + 7, bass + 12)):
            pluck(mix, start + beat * BEAT, note, 0.29, 0.19, 0.15)
        for step, note in enumerate((first, third, second, third, first, second, third, second)):
            pluck(mix, start + step * BEAT // 2, note, 0.23, 0.095, 0.30)
        for step, note in enumerate(melody):
            if note is not None:
                onset = start + step * BEAT // 2
                pluck(mix, onset, note, 0.34, 0.28, 0.48)
                pluck(mix, onset + 3 * BEAT // 4, note, 0.19, 0.045, 0.15)

    gain = 23000 / max(abs(sample) for sample in mix)
    samples = array("h", (round(gain * sample) for sample in mix))
    if sys.byteorder == "big":
        samples.byteswap()
    return samples


def main():
    output = Path(__file__).resolve().parents[2] / "data/music/land/bonus-grove.ogg"
    with tempfile.TemporaryDirectory(prefix="tsc-bonus-grove-") as work:
        source = Path(work) / "bonus-grove.wav"
        with wave.open(str(source), "wb") as target:
            target.setparams((1, 2, RATE, 0, "NONE", "not compressed"))
            target.writeframes(compose().tobytes())
        subprocess.run(
            ["ffmpeg", "-v", "error", "-y", "-i", str(source), "-ac", "2",
             "-c:a", "vorbis", "-strict", "experimental", "-q:a", "5", str(output)],
            check=True,
        )


if __name__ == "__main__":
    main()
