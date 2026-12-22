#!/usr/bin/env python3
"""Verify native live prototype's actual PPM readback, not art parity."""
import argparse
from pathlib import Path
from verify_dx_replay_capture import validate_ppm

parser = argparse.ArgumentParser(description=__doc__)
parser.add_argument("image", type=Path)
parser.add_argument("--width", type=int, default=960)
parser.add_argument("--height", type=int, default=540)
args = parser.parse_args()
try:
    width, height, colors = validate_ppm(args.image, args.width, args.height)
except (OSError, ValueError) as exc:
    parser.exit(1, f"FAIL live DX12 readback: {exc}\n")
print(f"PASS native live DX12 readback: {width}x{height}, {colors} sampled RGB colors")
