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
    # The standalone graphics fixture draws an exact 14x14 top-left
    # magenta HUD sentinel to prove color isolation. It is never game art.
    # Recognize that footprint (including small quantization variations)
    # without banning other legitimate magenta colors in the world.
    if size[0]>=19 and size[1]>=19 and all(
        data[(y*size[0]+x)*3]>=245 and
        data[(y*size[0]+x)*3+1]<=10 and
        data[(y*size[0]+x)*3+2]>=245
        for y in range(5,19) for x in range(5,19)
    ):
        raise ValueError(f"fixture-only HUD sentinel in game capture: {path.name}")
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


def verify_presets(prefix, size=(1920,1080)):
    frames = {name: ppm(Path(f"{prefix}-{name}.ppm"), size)
              for name in ("low","high","ultra")}
    if len(set(frames.values())) != 3:
        raise ValueError("preset gameplay captures are not distinct")
    return frames


def main(argv=None):
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("prefix", type=Path)
    parser.add_argument("--before", type=Path, help="optional separately verified baseline prefix")
    parser.add_argument("--presets", action="store_true", help="verify three 1080p game preset captures")
    args = parser.parse_args(argv)
    try:
        if args.presets:
            if args.before:
                raise ValueError("--before is only for the immersion matrix")
            for name,digest in verify_presets(args.prefix).items():
                print(f"{name}: {digest}")
            print("PASS three distinct 1080p game preset captures without fixture HUD sentinel")
            return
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
