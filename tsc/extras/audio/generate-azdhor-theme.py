#!/usr/bin/env python3
"""Render The Closed Archive, Lord Âzdhor's theme. Requires FFmpeg.

Copyright 2026 Lauri Ojansivu. Licensed under CC BY 4.0.
"""

from array import array
import math
from pathlib import Path
import subprocess
import sys
import tempfile
import wave

RATE = 44100
PULSE = RATE // 2

# Six pulses per bar. Voices create an uneasy minor-second motif near a slow pedal.
BARS = (
    (38, (50, 53), ((0, 62, 2), (2, 63, 1), (4, 57, 2))),
    (38, (49, 55), ((0, 61, 2), (3, 60, 2))),
    (42, (54, 57), ((0, 62, 3), (4, 66, 2))),
    (39, (51, 55), ((0, 63, 1), (1, 62, 1), (3, 58, 2))),
    (38, (50, 53), ((0, 69, 2), (3, 68, 1), (4, 62, 2))),
    (36, (48, 55), ((0, 60, 3), (3, 67, 2))),
    (43, (55, 58), ((0, 65, 2), (2, 66, 1), (4, 62, 2))),
    (45, (49, 55), ((0, 61, 2), (2, 57, 3))),
    (41, (53, 56), ((0, 65, 2), (3, 68, 2))),
    (44, (56, 59), ((0, 71, 2), (2, 70, 1), (4, 65, 2))),
    (39, (51, 55), ((0, 67, 3), (4, 63, 2))),
    (45, (54, 61), ((0, 66, 1), (1, 65, 1), (3, 61, 2))),
    (38, (50, 53), ((0, 62, 2), (2, 63, 1), (4, 57, 2))),
    (38, (49, 55), ((0, 61, 2), (3, 60, 2))),
    (42, (54, 57), ((0, 62, 3), (4, 66, 2))),
    (45, (49, 55), ((0, 63, 1), (1, 62, 1), (3, 61, 3))),
)


def add_voice(channels, onset, note, length, volume, pan, colour):
    left, right = channels
    left_gain = volume * math.sqrt(1 - pan)
    right_gain = volume * math.sqrt(pan)
    frequency = 440 * 2 ** ((note - 69) / 12)
    phase_step = math.tau * frequency / RATE
    attack = 0.013 if colour == "chime" else 0.18
    release = 0.12 if colour == "chime" else 0.3
    for index in range(length):
        time = index / RATE
        phase = index * phase_step
        envelope = min(1.0, time / attack, (length - index - 1) / (release * RATE))
        if colour == "chime":
            modulation = 1.8 * math.exp(-3.4 * time) * math.sin(phase * 2.71)
            signal = math.sin(phase + modulation) * math.exp(-1.9 * time)
        elif colour == "bow":
            vibrato = 0.24 * math.sin(math.tau * (4.7 * time + pan))
            signal = math.sin(phase + vibrato) + 0.28 * math.sin(2 * phase + vibrato)
            signal += 0.13 * math.sin(3 * phase)
        else:
            signal = math.sin(phase) + 0.48 * math.sin(2 * phase) + 0.10 * math.sin(4 * phase)
            signal *= 0.86 + 0.14 * math.sin(math.tau * 0.9 * time)
        sample = envelope * signal
        frame = (onset + index) % len(left)
        left[frame] += left_gain * sample
        right[frame] += right_gain * sample


def compose():
    channels = tuple(array("f", [0.0]) * (len(BARS) * 6 * PULSE) for _ in range(2))
    for bar, (root, chord, melody) in enumerate(BARS):
        start = bar * 6 * PULSE
        add_voice(channels, start, root - 12, 6 * PULSE, 0.18, 0.5, "pedal")
        add_voice(channels, start + 3 * PULSE, root, 3 * PULSE, 0.10, 0.48, "bow")
        for index, note in enumerate(chord):
            pan = (0.25, 0.73)[index]
            add_voice(channels, start, note, 6 * PULSE, 0.096, pan, "bow")
        for beat, note, span in melody:
            onset = start + beat * PULSE
            length = span * PULSE
            add_voice(channels, onset, note, length, 0.27, 0.38, "chime")
            add_voice(channels, onset + PULSE // 2, note, length, 0.07, 0.72, "chime")
            if 8 <= bar < 12:
                add_voice(channels, onset, note + 12, length, 0.052, 0.64, "bow")

    peak = max(abs(value) for channel in channels for value in channel)
    pcm = array("h", (round(25500 * value / peak) for frame in zip(*channels) for value in frame))
    if sys.byteorder == "big":
        pcm.byteswap()
    return pcm


def main():
    output = Path(__file__).resolve().parents[2] / "data/music/story/azdhor-theme.ogg"
    with tempfile.TemporaryDirectory(prefix="tsc-azdhor-theme-") as work:
        source = Path(work) / "azdhor-theme.wav"
        with wave.open(str(source), "wb") as target:
            target.setparams((2, 2, RATE, 0, "NONE", "not compressed"))
            target.writeframes(compose().tobytes())
        subprocess.run(
            ["ffmpeg", "-v", "error", "-y", "-i", str(source),
             "-c:a", "vorbis", "-strict", "experimental", "-q:a", "5",
             "-metadata", "title=The Closed Archive", "-metadata", "artist=Lauri Ojansivu",
             "-metadata", "license=CC BY 4.0", str(output)],
            check=True,
        )


if __name__ == "__main__":
    main()
