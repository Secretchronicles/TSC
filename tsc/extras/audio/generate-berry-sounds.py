#!/usr/bin/env python3
"""Regenerate the original TSC berry pickup sounds (requires FFmpeg for Ogg)."""

import math
from pathlib import Path
import shutil
import struct
import subprocess
import tempfile
import wave

RATE = 44100
SOUNDS = {
    # Two frequencies, duration, and relative level of the second harmonic.
    "mushroom.ogg": (420, 625, 0.22, 0.10),
    "fireplant.ogg": (350, 730, 0.25, 0.23),
    "mushroom_blue.wav": (520, 840, 0.24, 0.06),
    "mushroom_ghost.ogg": (485, 360, 0.30, 0.12),
    "live_up.ogg": (550, 925, 0.32, 0.16),
}


def write_pickup(path, low, high, duration, brightness):
    """Layer two short, overlapping tones with smooth attacks and releases."""
    frames = int(RATE * duration)
    phases = [0.0, 0.0]
    samples = bytearray()

    for index in range(frames):
        time = index / RATE
        sample = 0.0
        for voice, (frequency, delay, level) in enumerate(
            ((low, 0.0, 0.54), (high, 0.055, 0.40))
        ):
            age = time - delay
            if age < 0:
                continue
            progress = age / (duration - delay)
            attack = min(1.0, age / 0.008)
            envelope = math.sin(attack * math.pi / 2) ** 2 * (1 - progress) ** 2
            # A small pitch bend gives each note a soft plucked attack.
            phases[voice] += math.tau * frequency * (1 + 0.035 * math.exp(-50 * age)) / RATE
            phase = phases[voice]
            tone = math.sin(phase) + brightness * math.sin(2 * phase)
            sample += level * envelope * tone
        samples.extend(struct.pack("<h", round(sample * 26000)))

    with wave.open(str(path), "wb") as target:
        target.setparams((1, 2, RATE, frames, "NONE", "not compressed"))
        target.writeframes(samples)


def main():
    directory = Path(__file__).resolve().parents[2] / "data" / "sounds" / "item"
    with tempfile.TemporaryDirectory(prefix="tsc-berry-audio-") as work:
        for name, parameters in SOUNDS.items():
            output = directory / name
            wav = Path(work) / "pickup.wav"
            write_pickup(wav, *parameters)
            rendered = wav
            if output.suffix == ".ogg":
                rendered = Path(work) / name
                subprocess.run(
                    ["ffmpeg", "-v", "error", "-y", "-i", str(wav), "-ac", "2",
                     "-c:a", "vorbis", "-strict", "experimental", "-q:a", "5", str(rendered)],
                    check=True,
                )
            shutil.copyfile(rendered, output)


if __name__ == "__main__":
    main()
