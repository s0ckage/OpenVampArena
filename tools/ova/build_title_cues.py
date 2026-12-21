#!/usr/bin/env python3
# SPDX-License-Identifier: GPL-2.0-or-later
"""Rebuild only the title effects from rubberduck's archived CC0 sources."""
from array import array
from pathlib import Path
from subprocess import check_output
from zipfile import ZipFile
import sys
import wave


ROOT = Path(__file__).resolve().parents[2]
OUT = ROOT / "gamecode/assets/sound/openvamparena"
RATE = 44100


def emit(archive, name, milliseconds, peak, layers):
    samples = [0.0] * (RATE * milliseconds // 1000)
    for clip, trim, delay, pitch, level in layers:
        pcm = array("h", check_output([
            "ffmpeg", "-nostdin", "-v", "error", "-i", "pipe:0", "-ac", "1",
            "-ar", str(RATE), "-f", "s16le", "-"
        ], input=archive.read(clip + ".ogg")))
        if sys.byteorder != "little":
            pcm.byteswap()
        start = RATE * delay // 1000
        for i in range(start, len(samples)):
            index = RATE * trim / 1000 + (i - start) * pitch
            j = int(index)
            if j + 1 >= len(pcm):
                break
            value = pcm[j] + (pcm[j+1] - pcm[j]) * (index - j)
            samples[i] += level * value * min(1, (i-start) / 80)
    for i in range(len(samples)):
        samples[i] *= min(1, (len(samples)-1-i) / (len(samples)*0.4)) ** 2
    gain = 32767 * peak / max(map(abs, samples))
    output = array("h", (round(v * gain) for v in samples))
    if sys.byteorder != "little":
        output.byteswap()
    with wave.open(str(OUT / (name + ".wav")), "wb") as wav:
        wav.setparams((1, 2, RATE, 0, "NONE", ""))
        wav.writeframes(output.tobytes())


if __name__ == "__main__":
    with ZipFile(ROOT / "third-party/reviewed-media/water-splash-slime-sfx.zip") as sources:
        emit(sources, "title_splat", 225, .64, [
            ("slime_15", 46, 0, .85, .86), ("splash_10", 14, 4, .92, .62),
            ("slime_10", 75, 48, 1.13, .42)])
        emit(sources, "title_contact1", 99, .21, [("splash_09", 0, 0, .79, 1)])
        emit(sources, "title_contact2", 78, .14, [("splash_10", 14, 0, 1.03, 1)])
        emit(sources, "title_contact3", 124, .18, [("slime_09", 92, 0, 1.14, 1)])
        emit(sources, "title_contact4", 108, .12, [("splash_15", 48, 0, .93, 1)])
