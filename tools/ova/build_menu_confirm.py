#!/usr/bin/env python3
# SPDX-License-Identifier: GPL-2.0-or-later
"""Generate the original confirm click. The resulting WAV is dedicated to CC0-1.0."""
import math
from pathlib import Path
import struct
import wave


def synthesize():
    rate = 22050
    samples = []
    for frame in range(round(rate * 0.145)):
        t = frame / rate
        attack = min(1.0, t / 0.0009)
        body = math.sin(math.tau * (682 * t - 104 * t * t))
        click = math.sin(math.tau * 1847 * t) + 0.36 * math.sin(math.tau * 2993 * t)
        ring = math.sin(math.tau * 1023 * t)
        value = (body + 0.29 * ring) * math.exp(-42 * t) + 0.55 * click * math.exp(-280 * t)
        samples.append(value * attack * min(1, (0.145 - t) / 0.012))
    gain = 3932 / max(map(abs, samples))
    return b"".join(struct.pack("<h", round(x * gain)) for x in samples)


if __name__ == "__main__":
    path = Path(__file__).resolve().parents[2] / "media/release-masters/sound/openvamparena/ui/menu1.wav"
    path.parent.mkdir(parents=True, exist_ok=True)
    with wave.open(str(path), "wb") as out:
        out.setparams((1, 2, 22050, 0, "NONE", "not compressed"))
        out.writeframes(synthesize())
