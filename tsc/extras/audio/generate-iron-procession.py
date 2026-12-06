#!/usr/bin/env python3
"""Render Iron Procession from its original score and synthesized instruments.

Copyright 2026 Lauri Ojansivu. Licensed under CC BY 4.0.
Requires Python 3 and FFmpeg.
"""

from array import array
import math
from pathlib import Path
import random
import subprocess
import sys
import tempfile
import wave

RATE = 44100
EIGHTH = RATE // 4  # 120 beats per minute.
BAR = 8 * EIGHTH

# (MIDI note, length in eighth notes). None is a rest.
MOTIF = (
    ((None, 1), (64, 1), (69, 2), (67, 1), (64, 1), (63, 2)),
    ((62, 3), (65, 1), (67, 2), (65, 1), (62, 1)),
    ((60, 2), (64, 1), (67, 1), (72, 2), (71, 2)),
    ((68, 3), (71, 1), (76, 2), (71, 1), (68, 1)),
    ((None, 1), (64, 1), (69, 2), (72, 1), (71, 1), (67, 2)),
    ((65, 3), (69, 1), (74, 2), (72, 1), (69, 1)),
    ((67, 2), (70, 2), (69, 1), (67, 1), (64, 2)),
    ((63, 2), (68, 2), (64, 3), (None, 1)),
)
BRIDGE = (
    ((72, 4), (69, 2), (65, 2)),
    ((74, 3), (72, 1), (69, 2), (65, 2)),
    ((76, 2), (79, 2), (77, 3), (74, 1)),
    ((72, 4), (67, 2), (64, 2)),
    ((65, 3), (69, 1), (72, 2), (76, 2)),
    ((74, 3), (77, 1), (81, 2), (77, 2)),
    ((76, 2), (74, 1), (71, 1), (68, 2), (71, 2)),
    ((76, 3), (75, 1), (76, 2), (None, 2)),
)

# Bass root plus a close voicing for the string section.
MOTIF_HARMONY = (
    (45, 57, 60, 64), (38, 53, 57, 62),
    (48, 55, 60, 64), (40, 56, 59, 64),
    (45, 57, 60, 64), (41, 57, 60, 65),
    (43, 55, 58, 62), (40, 56, 59, 64),
)
BRIDGE_HARMONY = (
    (41, 53, 57, 60), (38, 53, 57, 62),
    (52, 55, 60, 64), (48, 55, 60, 64),
    (41, 53, 57, 60), (38, 53, 57, 62),
    (40, 56, 59, 64), (40, 56, 59, 64),
)

BRASS = (1.0, 0.42, 0.24, 0.12, 0.07)
STRINGS = (1.0, 0.31, 0.14, 0.09)
BASS = (1.0, 0.32, 0.08)


def mix_voice(channels, start, samples, volume, pan):
    left, right = channels
    left_gain = volume * math.sqrt(1 - pan)
    right_gain = volume * math.sqrt(pan)
    for offset, value in enumerate(samples):
        frame = (start + offset) % len(left)
        left[frame] += left_gain * value
        right[frame] += right_gain * value


def pitched(note, duration, harmonics, attack, cents=0):
    frequency = 440 * 2 ** ((note - 69 + cents / 100) / 12)
    phase_step = math.tau * frequency / RATE
    release = round(0.06 * RATE)
    for index in range(duration):
        envelope = min(1.0, index / (attack * RATE), (duration - index - 1) / release)
        phase = index * phase_step + 0.055 * math.sin(math.tau * 5.2 * index / RATE)
        value = sum(weight * math.sin(order * phase) for order, weight in enumerate(harmonics, 1))
        yield envelope * value


def drum(seed, low):
    randomizer = random.Random(seed)
    duration = round((0.42 if low else 0.18) * RATE)
    previous = 0.0
    for index in range(duration):
        time = index / RATE
        noise = randomizer.uniform(-1, 1)
        high = noise - previous
        previous = noise
        onset = min(time / 0.004, 1.0)
        if low:
            value = (math.sin(math.tau * (59 * time + 0.96 * (1 - math.exp(-57 * time))))
                     + 0.08 * high * math.exp(-30 * time))
            yield onset * value * math.exp(-10 * time)
        else:
            body = 0.28 * math.sin(math.tau * 172 * time)
            yield onset * (0.50 * high + body) * math.exp(-25 * time)


def compose():
    part = MOTIF + BRIDGE + MOTIF
    harmony = MOTIF_HARMONY + BRIDGE_HARMONY + MOTIF_HARMONY
    channels = tuple(array("f", [0.0]) * (len(part) * BAR) for _ in range(2))
    for bar, (melody, chord) in enumerate(zip(part, harmony)):
        root, *strings = chord
        start = bar * BAR
        bridge = 8 <= bar < 16
        for index, note in enumerate(strings):
            mix_voice(channels, start, pitched(note, BAR, STRINGS, 0.15, index * 3 - 3),
                      0.082 if bridge else 0.063, 0.22 + index * 0.27)
        for pulse, interval in ((0, 0), (3, 0), (4, 7), (6, 12)):
            mix_voice(channels, start + pulse * EIGHTH, pitched(root + interval, int(EIGHTH * 1.35), BASS, 0.025),
                      0.22 if pulse in (0, 4) else 0.13, 0.5)
        step = 0
        for note, span in melody:
            if note is not None:
                onset = start + step * EIGHTH
                length = int(span * EIGHTH * 0.94)
                mix_voice(channels, onset, pitched(note, length, BRASS, 0.052), 0.24, 0.43)
                if bridge or bar >= 16:
                    mix_voice(channels, onset + 600, pitched(note - 12, length, STRINGS, 0.065, 4), 0.079, 0.67)
                mix_voice(channels, onset + 3700, pitched(note, length, BRASS, 0.052, -5), 0.025, 0.73)
            step += span

        for pulse in (0, 4):
            mix_voice(channels, start + pulse * EIGHTH, drum(bar * 16 + pulse, True), 0.32, 0.48)
        for pulse, velocity in ((2, 0.22), (3.5, 0.085), (6, 0.24), (7.5, 0.10)):
            mix_voice(channels, start + round(pulse * EIGHTH),
                      drum(bar * 16 + int(pulse * 2), False), velocity, 0.57)
        if bar in (7, 15, 23):
            for pulse in (5, 5.5, 6.5, 7):
                mix_voice(channels, start + round(pulse * EIGHTH),
                          drum(1000 + bar * 16 + int(pulse * 2), False), 0.13, 0.59)

    gain = 27600 / max(abs(value) for channel in channels for value in channel)
    pcm = array("h", (round(gain * value) for frame in zip(*channels) for value in frame))
    if sys.byteorder == "big":
        pcm.byteswap()
    return pcm


def main():
    output = Path(__file__).resolve().parents[2] / "data/music/land/iron-procession.ogg"
    with tempfile.TemporaryDirectory(prefix="tsc-iron-procession-") as work:
        source = Path(work) / "iron-procession.wav"
        with wave.open(str(source), "wb") as target:
            target.setparams((2, 2, RATE, 0, "NONE", "not compressed"))
            target.writeframes(compose().tobytes())
        subprocess.run(
            ["ffmpeg", "-v", "error", "-y", "-i", str(source),
             "-c:a", "vorbis", "-strict", "experimental", "-q:a", "5",
             "-metadata", "title=Iron Procession", "-metadata", "artist=Lauri Ojansivu",
             "-metadata", "license=CC BY 4.0", str(output)],
            check=True,
        )


if __name__ == "__main__":
    main()
