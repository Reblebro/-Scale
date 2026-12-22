#!/usr/bin/env python3
"""Verify actual generated-world art frames, optionally compare same-camera baseline."""
from pathlib import Path
import argparse
from verify_immersion_captures import ppm

SCENES = ("trail", "lantern", "roots", "canopy")
PRESETS = ("low", "high", "ultra")
SIZE = (1280, 720)


def verify(prefix, size=SIZE):
    result = {}
    for scene in SCENES:
        for preset in PRESETS:
            path = Path(f"{prefix}-{scene}-{preset}.ppm")
            result[(scene, preset)] = ppm(path, size)
        if len({result[(scene, p)] for p in PRESETS}) != len(PRESETS):
            raise ValueError(f"indistinguishable preset framebuffer at {scene}")
    return result


def mean_abs_delta(a, b):
    def rgb(path):
        with path.open("rb") as stream:
            for _ in range(3):
                stream.readline()
            return stream.read()
    x, y = rgb(a), rgb(b)
    if len(x) != len(y) or not x:
        raise ValueError("comparison sizes differ")
    return sum(abs(u-v) for u, v in zip(x, y))/len(x)


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("prefix", type=Path)
    parser.add_argument("--before", type=Path)
    args = parser.parse_args()
    try:
        result = verify(args.prefix)
        if args.before:
            baseline = verify(args.before)
            for (scene, preset), digest in result.items():
                a = Path(f"{args.before}-{scene}-{preset}.ppm")
                b = Path(f"{args.prefix}-{scene}-{preset}.ppm")
                print(f"{scene}/{preset}: {'changed' if digest != baseline[(scene, preset)] else 'unchanged'}, mean RGB delta {mean_abs_delta(a,b):.3f}")
        print(f"PASS {len(result)} genuine art proof captures, distinct presets and no fixture-only HUD sentinel")
    except (OSError, ValueError) as exc:
        parser.exit(1, f"FAIL: {exc}\n")


if __name__ == "__main__":
    main()
