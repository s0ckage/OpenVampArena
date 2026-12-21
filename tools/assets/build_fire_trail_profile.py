"""Write the color and alpha across the OVA fire ribbon."""
from pathlib import Path
import struct
import sys


def main():
    target = Path(sys.argv[1])
    width, height = 64, 4
    header = struct.pack("<BBBHHBHHHHBB", 0, 0, 2, 0, 0, 0, 0, 0, width, height, 32, 0x28)
    profile = bytearray()
    for x in range(width):
        centre = 1.0 - abs(2.0 * x / (width - 1) - 1.0)
        alpha = round(255 * centre * centre * (3.0 - 2.0 * centre))
        core = max(0.0, 1.0 - abs((x + 0.5) * 2 / width - 1.0) / 0.66)
        core = core * core * (3.0 - 2.0 * core)
        profile.extend((round(27 + 64 * core), round(112 + 103 * core), 255, alpha))
    target.parent.mkdir(parents=True, exist_ok=True)
    target.write_bytes(header + profile * height)


if __name__ == "__main__":
    main()
