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


def night_crust_p90(path):
    # The exact seeded N3 lantern camera intersects the right split-world
    # crust above the foreground trees. Check its broad patch luminance,
    # not a global white-pixel ban (stars and lanterns should be bright).
    ppm(path, SIZE)
    with path.open("rb") as f:
        for _ in range(3):
            f.readline()
        data=f.read()
    w=SIZE[0]
    values=sorted(.2126*data[i]+.7152*data[i+1]+.0722*data[i+2]
                  for y in range(47,122) for x in range(625,662)
                  for i in [(y*w+x)*3])
    return values[int(.90*len(values))]


def verify_night_crust(prefix, before=None):
    for preset in PRESETS:
        path=Path(f"{prefix}-lantern-{preset}.ppm")
        value=night_crust_p90(path)
        previous=(f" (before {night_crust_p90(Path(f'{before}-lantern-{preset}.ppm')):.1f})"
                  if before else "")
        print(f"Night split-world crust {preset} p90 luma: {value:.1f}{previous}")
        if value>85:
            raise ValueError(f"night crust patch is overbright: {preset}")


def height_hud_metrics(path):
    """Sample the actual 1280x720 field HUD, not a test-only overlay."""
    ppm(path, SIZE)
    with path.open("rb") as f:
        for _ in range(3):
            f.readline()
        data=f.read()
    w=SIZE[0]
    backdrop=sorted(.2126*data[i]+.7152*data[i+1]+.0722*data[i+2]
                    for y in range(67,83) for x in range(18,23)
                    for i in [(y*w+x)*3])
    ink=sum(data[i]>=230 and data[i+1]>=210 and data[i+2]>=175
            for y in range(66,89) for x in range(24,145)
            for i in [(y*w+x)*3])
    return backdrop[len(backdrop)//2],ink


def verify_height_hud(prefix):
    for scene in SCENES:
        for preset in PRESETS:
            luma,ink=height_hud_metrics(Path(f"{prefix}-{scene}-{preset}.ppm"))
            print(f"Height HUD {scene}/{preset}: backing {luma:.1f}, bright ink {ink}")
            if luma>50 or ink<100:
                raise ValueError(f"height HUD lacks dark backing or readable glyphs: {scene}/{preset}")


def map_hud_metrics(path):
    """Sample the mirrored right-aligned map hint at native HUD size."""
    ppm(path, SIZE)
    with path.open("rb") as f:
        for _ in range(3):
            f.readline()
        data=f.read()
    w=SIZE[0]
    backdrop=sorted(.2126*data[i]+.7152*data[i+1]+.0722*data[i+2]
                    for y in range(67,83) for x in range(1257,1262)
                    for i in [(y*w+x)*3])
    ink=sum(data[i]>=230 and data[i+1]>=210 and data[i+2]>=175
            for y in range(66,89) for x in range(1020,1256)
            for i in [(y*w+x)*3])
    return backdrop[len(backdrop)//2],ink


def verify_map_hud(prefix):
    for scene in SCENES:
        for preset in PRESETS:
            luma,ink=map_hud_metrics(Path(f"{prefix}-{scene}-{preset}.ppm"))
            print(f"Map HUD {scene}/{preset}: backing {luma:.1f}, bright ink {ink}")
            if luma>50 or ink<100:
                raise ValueError(f"map HUD lacks dark backing or readable glyphs: {scene}/{preset}")


def verify_shore_polish(prefix):
    result={p:ppm(Path(f"{prefix}.shore-polish-{p}.ppm"),SIZE) for p in PRESETS}
    if len(set(result.values())) != len(PRESETS):
        raise ValueError("shoreline tier captures are indistinguishable")
    print("PASS three distinct, nonblank native shoreline tier captures")
    return result


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("prefix", type=Path)
    parser.add_argument("--before", type=Path)
    parser.add_argument("--night-crust", action="store_true", help="check lighting in the known seeded night crust region")
    parser.add_argument("--height-hud", action="store_true", help="require readable native field height badge in all seeded scenes")
    parser.add_argument("--map-hud", action="store_true", help="require readable mirrored map badge in all seeded scenes")
    parser.add_argument("--shore-prefix", type=Path, help="same-camera native shoreline trio from world-thread proof")
    args = parser.parse_args()
    try:
        result = verify(args.prefix)
        if args.before:
            baseline = verify(args.before)
            for (scene, preset), digest in result.items():
                a = Path(f"{args.before}-{scene}-{preset}.ppm")
                b = Path(f"{args.prefix}-{scene}-{preset}.ppm")
                print(f"{scene}/{preset}: {'changed' if digest != baseline[(scene, preset)] else 'unchanged'}, mean RGB delta {mean_abs_delta(a,b):.3f}")
        if args.night_crust:
            verify_night_crust(args.prefix,args.before)
        if args.height_hud:
            verify_height_hud(args.prefix)
        if args.map_hud:
            verify_map_hud(args.prefix)
        if args.shore_prefix:
            verify_shore_polish(args.shore_prefix)
        print(f"PASS {len(result)} genuine art proof captures, distinct presets and no fixture-only HUD sentinel")
    except (OSError, ValueError) as exc:
        parser.exit(1, f"FAIL: {exc}\n")


if __name__ == "__main__":
    main()
