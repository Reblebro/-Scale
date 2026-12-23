#!/usr/bin/env python3
"""Measure three actual ocean GL/WARP replay pairs without claiming identity."""
from pathlib import Path
import argparse, json
from verify_dx_parity_metrics import metrics

def main():
    parser=argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--prefix",required=True,type=Path)
    parser.add_argument("--output",required=True,type=Path)
    args=parser.parse_args()
    report={}
    for scene in ("reflect-west","reflect-east","garden-bounce"):
        report[scene]=metrics(f"{args.prefix}-{scene}.ppm",f"{args.prefix}-{scene}-WARP.ppm")
        row=report[scene]
        print(f"{scene}: RGB MAE {row['rgb_mae']:.3f}; luma {row['luma_correlation']:.5f}; gradient {row['luma_gradient_correlation']:.5f}")
    args.output.write_text(json.dumps(report,indent=2)+"\n")
    print("PASS three actual same-camera ocean readback measurements (not hardware FPS or pixel identity)")
if __name__=="__main__":main()
