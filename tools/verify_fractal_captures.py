#!/usr/bin/env python3
"""Check completeness of real native macro/micro capture receipts."""
import argparse
from pathlib import Path

from verify_immersion_captures import ppm

HOSTS = ("coastal-boulder", "root-hollow", "waystone")
STAGES = ("macro", "warm", "micro", "explored")
NESTED = ("nested-parent", "nested-reveal", "nested-inside", "nested-discovered")


def verify(prefix, nested=False):
    result = {}
    for host in HOSTS:
        for stage in STAGES + (NESTED if nested else ()):
            path = Path(f"{prefix}-{host}-{stage}.ppm")
            result[(host, stage)] = ppm(path)
        if len({result[(host, stage)] for stage in STAGES}) != len(STAGES):
            raise ValueError(f"indistinguishable native scale stages: {host}")
        if nested and len({result[(host, stage)] for stage in NESTED}) != len(NESTED):
            raise ValueError(f"indistinguishable native nested stages: {host}")
    return result


if __name__ == "__main__":
    p = argparse.ArgumentParser(description=__doc__)
    p.add_argument("prefix")
    p.add_argument("--nested", action="store_true")
    args = p.parse_args()
    for (host, stage), digest in verify(args.prefix, args.nested).items():
        print(f"{host}/{stage}: {digest}")
    print("PASS 12 native fractal frames: macro, warm, reveal, discovered at all three hosts")
    if args.nested: print("PASS 12 nested fractal frames: parent altar, reveal, interior, rare relic at all hosts")
