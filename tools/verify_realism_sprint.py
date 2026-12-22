#!/usr/bin/env python3
"""Check that actual game captures prove the new realism paths were exercised."""
import argparse
from pathlib import Path
from verify_immersion_captures import ppm

WEATHER = ("coastal-mist", "forest-shafts", "dawn", "night",
           "front-clear", "front-overcast")
STORY = ("driftwood", "boulder", "reef", "waystone")
TACTILE = ("ground-still", "ground-brush", "ground-tier-1", "ground-tier-2",
           "lantern-wind-a", "lantern-wind-b", "water-plume", "stone-impact",
           "stone-chips")


def digest(prefix, suffix, size=(1280, 720)):
    return ppm(Path(f"{prefix}-{suffix}.ppm"), size)


def low_raster_delta(prefix, scene):
    # Native GL draws can round a few edge pixels differently as cached
    # geometry finishes. Do not accept a real color/lighting change: the
    # exact standalone weather fixture still requires bit equality.
    def pixels(state):
        with Path(f"{prefix}-{scene}-low-{state}.ppm").open("rb") as stream:
            for _ in range(3):
                stream.readline()
            return stream.read()
    a, b = pixels("base"), pixels("live")
    if len(a) != len(b) or len(a) != 1280 * 720 * 3:
        raise ValueError("Low weather raster size changed")
    count = 0
    peak = 0
    for i in range(0, len(a), 3):
        delta = max(abs(a[i+j] - b[i+j]) for j in range(3))
        if delta:
            count += 1
            peak = max(peak, delta)
            if count > 16 or peak > 1:
                raise ValueError(f"Low weather control changed: {scene} ({count} pixels, peak {peak})")
    return count, peak


def distinct(a, b, context):
    if a == b:
        raise ValueError(f"identical captured control and live frame: {context}")


def verify(weather, story, tactile, floor):
    for scene in WEATHER:
        for tier in ("low", "high", "ultra"):
            a, b = (digest(weather, f"{scene}-{tier}-{state}")
                    for state in ("base", "live"))
            if tier == "low":
                if a != b:
                    count, peak = low_raster_delta(weather, scene)
                    print(f"Low {scene}: {count}/921600 raster pixels, peak {peak}/255 (within strict edge tolerance)")
                else:
                    print(f"Low {scene}: byte-exact")
            else:
                distinct(a, b, f"{scene}/{tier}")
    print("PASS 36 native weather frames: six near-identical Low controls and twelve changed High/Ultra pairs")
    for scene in STORY:
        distinct(digest(story, f"{scene}-low"), digest(story, f"{scene}-ultra"), scene)
    print("PASS eight generated-world coastal story captures")
    shots = {label: digest(tactile, label, (960, 540) if label.startswith("ground-tier-") else (1280, 720))
             for label in TACTILE}
    for a, b in (("ground-still", "ground-brush"), ("ground-tier-1", "ground-tier-2"),
                 ("lantern-wind-a", "lantern-wind-b"), ("stone-impact", "stone-chips")):
        distinct(shots[a], shots[b], f"{a}/{b}")
    print("PASS nine tactile captures: distinct rustle, tier, sway and impact pairs")
    for view in ("floor", "ground-close"):
        images = [digest(floor, f"{view}-{tier}", (960, 540) if view == "floor" else (1280, 720))
                  for tier in ("sparse", "high", "ultra")]
        if len(set(images)) != 3:
            raise ValueError(f"indistinguishable ground quality tiers: {view}")
    print("PASS six ground-cover and close-up material captures")


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    for name in ("weather", "story", "tactile", "floor"):
        parser.add_argument(f"--{name}", required=True, type=Path)
    args = parser.parse_args()
    try:
        verify(args.weather, args.story, args.tactile, args.floor)
    except (OSError, ValueError) as error:
        parser.exit(1, f"FAIL realism capture matrix: {error}\n")


if __name__ == "__main__":
    main()
