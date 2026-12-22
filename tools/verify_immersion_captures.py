#!/usr/bin/env python3
"""Validate the actual native !Scale immersion capture matrix.

Checks completeness and basic visual variation, not artistic quality,
hardware performance or byte equality across OpenGL drivers.
"""
import argparse
import hashlib
from pathlib import Path

VIEWPOINTS = ("land-aerial", "coast")
TIMES = ("dawn", "noon", "sunset", "twilight", "night")
VARIANTS = TIMES + ("low", "ultra")
SIZE = (1280, 720)


def ppm(path, size=SIZE):
    with Path(path).open("rb") as image:
        if image.readline() != b"P6\n":
            raise ValueError(f"not a binary PPM: {path.name}")
        if image.readline().strip() != f"{size[0]} {size[1]}".encode():
            raise ValueError(f"wrong drawable size: {path.name}")
        if image.readline().strip() != b"255":
            raise ValueError(f"wrong color depth: {path.name}")
        data = image.read()
    if len(data) != size[0] * size[1] * 3:
        raise ValueError(f"truncated or oversized pixel buffer: {path.name}")
    # A blank or solid color is not meaningful native visual evidence.
    if len(set(data[::3])) < 2 and len(set(data[1::3])) < 2 and len(set(data[2::3])) < 2:
        raise ValueError(f"solid color frame: {path.name}")
    return hashlib.sha256(data).hexdigest()


def verify(prefix, size=SIZE):
    frames = {}
    for place in VIEWPOINTS:
        for variant in VARIANTS:
            path = Path(f"{prefix}-{place}-{variant}.ppm")
            frames[(place, variant)] = ppm(path, size)
        if len({frames[(place, t)] for t in TIMES}) != len(TIMES):
            raise ValueError(f"one or more solar capture times are identical at {place}")
        if frames[(place, "low")] == frames[(place, "ultra")]:
            raise ValueError(f"Low and Ultra captures are identical at {place}")
    return frames


def main(argv=None):
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("prefix", type=Path)
    parser.add_argument("--before", type=Path, help="optional separately verified baseline prefix")
    args = parser.parse_args(argv)
    try:
        current = verify(args.prefix)
        if args.before:
            previous = verify(args.before)
            changed = [f"{p}/{v}" for (p, v), digest in current.items()
                       if digest != previous[(p, v)]]
            print(f"{len(changed)}/{len(current)} native RGB frames differ from baseline")
        for (place, variant), digest in current.items():
            print(f"{place}/{variant}: {digest}")
        print(f"PASS {len(current)} valid native immersion frames; varied solar times and quality presets")
    except (OSError, ValueError) as exc:
        parser.exit(1, f"FAIL: {exc}\n")


if __name__ == "__main__":
    main()
