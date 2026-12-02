#!/usr/bin/env python3
"""Independent audit of Horizon WITNESS logs. Diagnostic only, not a release gate."""
import argparse
import math
import re
import statistics
from pathlib import Path

SCENES = ("loading", "inhabited_loading")
METRICS = ("avg_fps", "p95_ms", "p99_ms", "worst_ms", "total_ms")

def number(fields, key):
    value = float(fields[key])
    if not math.isfinite(value) or value < 0:
        raise ValueError(f"invalid {key}: {value}")
    return value

def read(path):
    rows = {}
    for line in Path(path).read_text().splitlines():
        match = re.search(r"(?:^|\s)WITNESS (\S+) (.*)$", line)
        if not match:
            continue
        label, raw = match.groups()
        if label in rows:
            raise ValueError(f"{path}: duplicate witness {label}")
        rows[label] = dict(field.split("=", 1) for field in raw.split())
    for scene in SCENES:
        fields = rows[scene]
        n = number(fields, "frames")
        if n < 1 or n != int(n):
            raise ValueError(f"{path}: invalid sample size")
        for metric in METRICS:
            if number(fields, metric) <= 0:
                raise ValueError(f"{path}: nonpositive {metric}")
        if not number(fields, "p95_ms") <= number(fields, "p99_ms") <= number(fields, "worst_ms"):
            raise ValueError(f"{path}: inconsistent quantiles")
        if not math.isclose(number(fields, "avg_fps"), 1000*n/number(fields, "total_ms"), rel_tol=0.001):
            raise ValueError(f"{path}: inconsistent FPS and elapsed time")
        if math.ceil(.99*n) == n and not math.isclose(number(fields, "p99_ms"), number(fields, "worst_ms"), rel_tol=1e-5):
            raise ValueError(f"{path}: nearest-rank p99 must equal maximum")
    number(rows["first_site_remaining"], "first_site_wall_ms")
    if not rows["physical_site"].get("checksum"):
        raise ValueError(f"{path}: missing site checksum")
    return rows

def compare(a, b):
    if a["physical_site"] != b["physical_site"]:
        raise ValueError("site identity/checksum differs")
    output = {}
    for scene in SCENES:
        for field in ("frames", "stage", "revision"):
            if a[scene][field] != b[scene][field]:
                raise ValueError(f"{scene}: mismatched {field}")
        n = int(a[scene]["frames"])
        print(f"{scene}: {n} frames, p99 rank {math.ceil(.99*n)}/{n}")
        if math.ceil(.99*n) == n:
            print("  WARNING: p99 is a single maximum, not robust tail evidence")
        for metric in METRICS:
            x, y = (number(z[scene], metric) for z in (a,b))
            output[f"{scene}.{metric}"] = 100*(y/x-1)
    x,y = (number(z["first_site_remaining"], "first_site_wall_ms") for z in (a,b))
    if x <= 0 or y <= 0:
        raise ValueError("missing positive first-site wall time")
    output["first_site.wall_ms"] = 100*(y/x-1)
    return output

def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--pair", nargs=2, action="append", required=True,
                        metavar=("BASELINE_LOG", "CANDIDATE_LOG"))
    args = parser.parse_args()
    results = [compare(read(a), read(b)) for a,b in args.pair]
    print(f"Paired comparisons: {len(results)}")
    for metric in results[0]:
        values = [r[metric] for r in results]
        print(f"{metric}: median change {statistics.median(values):+.2f}%, range [{min(values):+.2f}%, {max(values):+.2f}%]")
    if len(results) < 3:
        print("WARNING: fewer than three independent pairs; repeatability unestablished")
    print("Diagnostic only: configuration equivalence, startup, traversal, pixels and physical GPU require separate evidence.")

if __name__ == "__main__":
    main()
