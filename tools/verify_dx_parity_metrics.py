#!/usr/bin/env python3
"""Measured same-camera GL vs native DX12 RGB and luma/gradient parity.
No retouching, resampling, masking or normalization by scene content.
"""
import argparse
import json
import math
from pathlib import Path

BASELINE = {
    "waymark": (10.23, .979), "coast": (2.84, .961),
    "boulder": (2.35, .896), "forest": (13.20, .789),
    "night": (1.61, .920), "ultra": (11.63, .669),
}

def read_ppm(path):
    with open(path, "rb") as f:
        if f.readline().strip() != b"P6":
            raise ValueError(f"{path}: not native RGB PPM")
        w, h = map(int, f.readline().split())
        if not 1 <= w <= 4096 or not 1 <= h <= 4096 or f.readline().strip() != b"255":
            raise ValueError(f"{path}: invalid image bounds")
        rgb = f.read(w*h*3+1)
        if len(rgb) != w*h*3:
            raise ValueError(f"{path}: invalid readback length")
        if len(set(rgb[::max(1, len(rgb)//65536)])) < 12:
            raise ValueError(f"{path}: no adequate variation")
        return w, h, rgb

def correlation(xs, ys):
    n = sx = sy = sxx = syy = sxy = 0
    for x, y in zip(xs, ys):
        n += 1
        sx += x; sy += y; sxx += x*x; syy += y*y; sxy += x*y
    denom = (n*sxx-sx*sx)*(n*syy-sy*sy)
    return (n*sxy-sx*sy)/math.sqrt(denom) if denom > 0 else 0.0

def metrics(a, b):
    w,h,x=read_ppm(a)
    wb,hb,y=read_ppm(b)
    if (w,h) != (wb,hb):
        raise ValueError("native captures must have identical dimensions")
    mae=sum(abs(i-j) for i,j in zip(x,y))/len(x)
    # Integer weighted RGB luma has exact sums; gradient magnitude uses
    # both directions with a fixed 1-pixel forward difference.
    def luma(p): return [54*r+183*g+19*b for r,g,b in zip(p[0::3],p[1::3],p[2::3])]
    lx,ly=luma(x),luma(y)
    def grad(l):
        return (abs(l[i+1]-l[i])+abs(l[i+w]-l[i]) for row in range(h-1)
                for i in range(row*w,(row+1)*w-1))
    return dict(width=w,height=h,rgb_mae=mae,luma_correlation=correlation(lx,ly),
                luma_gradient_correlation=correlation(grad(lx),grad(ly)))

def main():
    p=argparse.ArgumentParser()
    p.add_argument("--pair",nargs=3,action="append",required=True,metavar=("NAME","GL_PPM","DX_PPM"))
    p.add_argument("--output",type=Path,required=True)
    args=p.parse_args()
    report={}
    for name,gl,dx in args.pair:
        if name not in BASELINE or name in report:
            raise ValueError("invalid or duplicate scene label")
        result=metrics(gl,dx)
        base_mae,base_grad=BASELINE[name]
        result.update(prior_rgb_mae=base_mae,prior_gradient_correlation=base_grad,
                      improved_mae=result["rgb_mae"]<base_mae,
                      improved_gradient=result["luma_gradient_correlation"]>base_grad)
        report[name]=result
        print(f"{name}: RGB MAE {result['rgb_mae']:.3f}; luma {result['luma_correlation']:.5f}; gradient {result['luma_gradient_correlation']:.5f}")
    if set(report)!=set(BASELINE):
        raise ValueError("all six actual scenes are required")
    args.output.write_text(json.dumps(report,indent=2)+"\n")
    # The older reference uses a different content tree; it is contextual,
    # not a claim that a shader alone caused every difference. Fail closed
    # if either requested scene worsens BOTH previous reference measures.
    for name in ("forest","ultra"):
        if not (report[name]["improved_mae"] or report[name]["improved_gradient"]):
            raise SystemExit(f"{name} parity worsened both previous reference measures; inspect actual captures")
    print("PASS six distinct native same-camera parity receipts; check JSON for each individual metric")
if __name__=="__main__": main()
