#!/usr/bin/env python3
"""Check completeness of real native macro/micro capture receipts."""
import argparse
from pathlib import Path

from verify_immersion_captures import ppm

HOSTS = ("coastal-boulder", "root-hollow", "waystone")
STAGES = ("macro", "warm", "micro", "explored")


def verify(prefix):
    result = {}
    for host in HOSTS:
        for stage in STAGES:
            path = Path(f"{prefix}-{host}-{stage}.ppm")
            result[(host, stage)] = ppm(path)
        if len({result[(host, stage)] for stage in STAGES}) != len(STAGES):
            raise ValueError(f"indistinguishable native scale stages: {host}")
    return result


if __name__ == "__main__":
    p = argparse.ArgumentParser(description=__doc__)
    p.add_argument("prefix")
    args = p.parse_args()
    for (host, stage), digest in verify(args.prefix).items():
        print(f"{host}/{stage}: {digest}")
    print("PASS 12 native fractal frames: macro, warm, reveal, discovered at all three hosts")
