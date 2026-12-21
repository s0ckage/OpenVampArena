"""Synthesize the original OVA match-end cue as mono 48 kHz PCM."""
import argparse
import math
from pathlib import Path
import random
import struct
import wave


SAMPLE_RATE = 48_000
DURATION = 0.76


def hit(t, frequency, decay):
    if t < 0:
        return 0
    attack = min(t / 0.007, 1.0)
    fundamental = math.sin(math.tau * frequency * t)
    shell = 0.29 * math.sin(math.tau * 2.08 * frequency * t) * math.exp(-15 * t)
    click = 0.14 * math.sin(math.tau * 8.7 * frequency * t) * math.exp(-64 * t)
    return attack * (fundamental + shell + click) * math.exp(-t / decay)


def synthesize():
    rng = random.Random(972087)
    previous_noise = 0.0
    frames = []
    for index in range(round(DURATION * SAMPLE_RATE)):
        t = index / SAMPLE_RATE
        noise = rng.uniform(-1, 1)
        transient = (noise - previous_noise) * 0.044 * min(t / 0.003, 1) * math.exp(-75 * t)
        previous_noise = noise
        bass = 0.26 * hit(t, 112, 0.065)
        first = 0.43 * hit(t, 280, 0.105)
        second = 0.35 * hit(t - 0.16, 374, 0.125)
        upper = 0.064 * hit(t - 0.16, 563, 0.085)
        tail = min((DURATION - t) / 0.068, 1)
        frames.append((bass + first + second + upper + transient) * tail)
    peak = max(map(abs, frames))
    return struct.pack(f'<{len(frames)}h', *(round(sample * 20_000 / peak) for sample in frames))


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("output", type=Path)
    args = parser.parse_args()
    args.output.parent.mkdir(parents=True, exist_ok=True)
    with wave.open(str(args.output), "wb") as output:
        output.setparams((1, 2, SAMPLE_RATE, 0, "NONE", "not compressed"))
        output.writeframes(synthesize())


if __name__ == "__main__":
    main()
