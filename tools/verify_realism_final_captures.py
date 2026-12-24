#!/usr/bin/env python3
"""Reject blank, stale or repeated native realism proof captures.
These are presentation assertions, not physical hardware or visual parity claims.
"""
import argparse
from pathlib import Path

def read_ppm(path):
    with Path(path).open("rb") as f:
        if f.readline()!=b"P6\n":
            raise ValueError(f"{path}: expected native RGB PPM")
        w,h=map(int,f.readline().split())
        if f.readline()!=b"255\n":
            raise ValueError(f"{path}: expected RGB8")
        pixels=f.read()
    if (w,h)!=(1280,720) or len(pixels)!=w*h*3:
        raise ValueError(f"{path}: incorrect native proof extent or incomplete capture")
    return w,h,pixels

def center(frame):
    w,h,pixels=frame
    for y in range(h//4,3*h//4):
        row=pixels[(y*w+w//4)*3:(y*w+3*w//4)*3]
        yield from zip(row[::3],row[1::3],row[2::3])

def changed(a,b,label,minimum=100):
    count=sum(max(abs(x-y) for x,y in zip(p,q))>3 for p,q in zip(center(a),center(b)))
    if count<minimum:
        raise ValueError(f"{label}: only {count} changed central pixels; stale or absent proof")
    print(f"PASS {label}: {count} changed central pixels")

def main():
    parser=argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--mining",required=True,type=Path)
    parser.add_argument("--witness",required=True,type=Path)
    parser.add_argument("--dualsense",required=True,type=Path)
    args=parser.parse_args()
    try:
        mining=[read_ppm(f"{args.mining}-stone-fracture-{stage}.ppm") for stage in ("early","middle","late")]
        changed(mining[0],mining[1],"early -> middle fracture")
        changed(mining[1],mining[2],"middle -> late fracture")
        changed(mining[2],read_ppm(f"{args.mining}-stone-placement.ppm"),"mining -> exact placement")
        witness=[read_ppm(p) for p in (args.witness,f"{args.witness}-scale-2cm.ppm",f"{args.witness}-scale-mm.ppm")]
        changed(witness[0],witness[1],"macro -> 2.34 cm Witness encounter")
        changed(witness[1],witness[2],"2.34 cm -> 1.46 mm Witness encounter")
        settings=read_ppm(f"{args.dualsense}-dualsense-settings.ppm")
        unique=len(set(center(settings)))
        if unique<100:
            raise ValueError(f"DualSense settings capture has only {unique} distinct central colors")
        print(f"PASS native DualSense settings image: {unique} distinct central colors")
    except (ValueError,OSError) as failure:
        parser.exit(1,f"FAIL realism final capture gate: {failure}\n")
if __name__=="__main__":
    main()
