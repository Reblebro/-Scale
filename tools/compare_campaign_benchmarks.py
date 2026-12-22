#!/usr/bin/env python3
"""Compare paired native !Scale campaign profiles without hiding regressions.

Input is --benchmark-campaign stdout and its optional full-size PPM captures.
No game files are changed. A failed comparison never becomes a passing report.
"""
import argparse
import hashlib
import math
import statistics
from pathlib import Path

TIERS = (0, 2, 5)
COUNTERS = ("fence_timeouts", "fence_failures", "fence_creation_failures")
MEASURES = ("completed_fps", "mean_ms", "p95_ms", "p99_ms")
POSE_KEYS = ("seed", "pose", "shore", "output", "render_scale", "shadows", "foliage", "aa")


def fields(line):
    parts = line.split()[1:]
    result = {}
    for part in parts:
        key, sep, value = part.partition("=")
        if not sep or not value or key in result:
            raise ValueError(f"malformed or duplicate benchmark field: {part}")
        result[key] = value
    return result


def read_run(path):
    header = None
    renderer = None
    rows = {}
    anchors = {}
    gpu = {}
    tier = None
    for line in Path(path).read_text(encoding="utf-8").splitlines():
        if line.startswith("GL_RENDERER="):
            if renderer is not None or not line.partition("=")[2].strip():
                raise ValueError("missing or duplicate renderer identity")
            renderer=line.partition("=")[2].strip()
        elif line.startswith("CAMPAIGN seed="):
            if header is not None:
                raise ValueError("multiple campaign profiles in one log")
            raw = fields(line)
            header = tuple(raw[k] for k in POSE_KEYS)
            if raw["output"] != "1920x1080" or raw["aa"] != "1":
                raise ValueError("unexpected native campaign resolution or AA")
        elif line.startswith("CAMPAIGN zoom="):
            if header is None:
                raise ValueError("missing campaign header")
            raw = fields(line)
            tier = int(raw["zoom"])
            if tier not in TIERS or tier in rows or int(raw["frames"]) != 300:
                raise ValueError("missing, repeated or nonstandard benchmark tier")
            if not 0<=int(raw["budget_hits"])<=300:
                raise ValueError("invalid frame budget hit count")
            if "terrain_near_first_frames" in raw and not 0<=int(raw["terrain_near_first_frames"])<=300:
                raise ValueError("invalid terrain ordering frame count")
            if any(int(raw[k]) != 0 for k in COUNTERS):
                raise ValueError(f"tier {tier} GPU fence failure")
            row = {k: float(raw[k]) for k in MEASURES}
            if not all(math.isfinite(v) and v > 0 for v in row.values()):
                raise ValueError("nonfinite or nonpositive frame timing")
            if row["p95_ms"] > row["p99_ms"]:
                raise ValueError("inconsistent percentiles")
            anchor=tuple(float(v) for v in raw["anchor"].split(","))
            if len(anchor)!=3 or not all(math.isfinite(v) for v in anchor):
                raise ValueError("invalid measured camera anchor")
            anchors[tier]=anchor
            rows[tier] = row
            gpu[tier] = {}
        elif line.startswith("gpu_stream "):
            if tier is None:
                raise ValueError("GPU phase before a tier")
            phase, *values = line.split()[1:]
            record = fields("phase " + " ".join(values))
            if phase in gpu[tier]:
                raise ValueError("duplicate GPU phase")
            metrics = {k: float(record[k]) for k in ("mean_ms", "p95_ms")}
            if not all(math.isfinite(v) and v >= 0 for v in metrics.values()):
                raise ValueError("invalid GPU phase timing")
            gpu[tier][phase] = metrics
        elif line.startswith("GPU_TIMERS invalid"):
            raise ValueError("native GPU timestamps invalid")
    if header is None or renderer is None or set(rows) != set(TIERS):
        raise ValueError("incomplete campaign benchmark")
    if any(gpu.values()):
        expected = {"simulation", "setup", "detail", "chunks", "shadows", "terrain", "actors", "sky", "hud_and_post"}
        if any(set(v) != expected for v in gpu.values()):
            raise ValueError("incomplete GPU phase measurements")
    return (renderer,) + header + tuple(anchors[tier] for tier in TIERS) + (any(gpu.values()),), rows, gpu


def image_hashes(directory):
    result = {}
    for tier in TIERS:
        path = Path(directory) / f"zoom-{tier}.ppm"
        with path.open("rb") as source:
            header = source.readline() + source.readline() + source.readline()
            if header != b"P6\n1920 1080\n255\n":
                raise ValueError(f"unexpected capture header: {path}")
            pixels = source.read()
        if len(pixels) != 1920 * 1080 * 3:
            raise ValueError(f"incomplete capture: {path}")
        result[tier] = hashlib.sha256(pixels).hexdigest()
    return result


def compare(baseline, candidate, baseline_images=None, candidate_images=None):
    if not baseline or len(baseline) != len(candidate):
        raise ValueError("supply an equal, nonzero number of paired logs")
    a, b = [read_run(p) for p in baseline], [read_run(p) for p in candidate]
    if any(header != a[0][0] for header, _, _ in a + b):
        raise ValueError("renderer, seed, pose, measured anchors, GPU instrumentation or graphics options changed")
    if bool(baseline_images) != bool(candidate_images):
        raise ValueError("provide both capture directories, or neither")
    parity = None
    if baseline_images:
        left, right = image_hashes(baseline_images), image_hashes(candidate_images)
        parity = {tier: left[tier] == right[tier] for tier in TIERS}
    output = {}
    for tier in TIERS:
        median = lambda runs, key: statistics.median(r[tier][key] for _, r, _ in runs)
        old = {k: median(a, k) for k in MEASURES}
        new = {k: median(b, k) for k in MEASURES}
        phases={}
        for phase in a[0][2][tier]:
            phase_median=lambda runs: statistics.median(g[tier][phase]["mean_ms"] for _,_,g in runs)
            phases[phase]=(phase_median(a),phase_median(b))
        output[tier] = (old, new, (new["mean_ms"]/old["mean_ms"]-1)*100,
                        (new["p95_ms"]/old["p95_ms"]-1)*100, phases)
    return output, parity


def main(argv=None):
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--baseline", nargs="+", type=Path, required=True)
    parser.add_argument("--candidate", nargs="+", type=Path, required=True)
    parser.add_argument("--baseline-images", type=Path)
    parser.add_argument("--candidate-images", type=Path)
    parser.add_argument("--max-regression", type=float, default=2.0,
                        help="maximum permitted median mean/p95 regression in percent")
    parser.add_argument("--min-improvement", type=float, default=None,
                        help="require at least one tier to improve mean frame time by this percent")
    args = parser.parse_args(argv)
    if not math.isfinite(args.max_regression) or args.max_regression < 0:
        parser.error("max regression must be finite and nonnegative")
    if args.min_improvement is not None and (not math.isfinite(args.min_improvement) or args.min_improvement < 0):
        parser.error("min improvement must be finite and nonnegative")
    try:
        timings, parity = compare(args.baseline, args.candidate, args.baseline_images, args.candidate_images)
    except (OSError, KeyError, ValueError) as exc:
        parser.exit(2, f"Invalid evidence: {exc}\n")
    failed = False
    print(f"Paired runs: {len(args.baseline)}; median of per-run statistics")
    for tier, (old, new, mean_delta, p95_delta, phases) in timings.items():
        print(f"zoom {tier}: mean {old['mean_ms']:.3f} -> {new['mean_ms']:.3f} ms ({mean_delta:+.2f}%); "
              f"p95 {old['p95_ms']:.3f} -> {new['p95_ms']:.3f} ms ({p95_delta:+.2f}%); "
              f"completed FPS {old['completed_fps']:.2f} -> {new['completed_fps']:.2f}")
        for phase,(before,after) in sorted(phases.items(),key=lambda entry:-entry[1][0])[:3]:
            print(f"  GPU stream {phase}: {before:.3f} -> {after:.3f} ms")
        failed |= max(mean_delta, p95_delta) > args.max_regression
        if parity is not None:
            print(f"  native RGB capture: {'identical' if parity[tier] else 'DIFFERENT'}")
            failed |= not parity[tier]
    if args.min_improvement is not None and min(row[2] for row in timings.values())>-args.min_improvement:
        print("Required mean frame-time improvement not achieved.")
        failed=True
    if parity is None:
        print("Visual parity NOT checked.")
    print("FAIL: specified comparison gates" if failed else "PASS: specified comparison gates")
    return int(failed)


if __name__ == "__main__":
    raise SystemExit(main())
