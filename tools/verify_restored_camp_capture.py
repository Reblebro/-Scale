#!/usr/bin/env python3
"""Fail the actual Page 10 camp witness if its empty cyan frontier reappears."""
from pathlib import Path
import argparse

def measured(path):
    with Path(path).open("rb") as f:
        if f.readline().strip()!=b"P6":raise ValueError("expected native RGB PPM")
        w,h=map(int,f.readline().split())
        if (w,h)!=(1280,720) or f.readline().strip()!=b"255":raise ValueError("unexpected Page 10 camera extent")
        data=f.read()
    if len(data)!=w*h*3:raise ValueError("truncated native capture")
    # Same fixed restored-camp camera, left lower screen below the
    # horizon; the historic capture had 100% exposed flat cyan here.
    # This region excludes the rifle model and HUD.
    colors=set();n=sky=grass=0
    for y in range(int(h*.55),int(h*.85),2):
        for x in range(int(w*.06),int(w*.30),2):
            k=3*(y*w+x);r,g,b=data[k:k+3]
            colors.add((r,g,b));n+=1
            sky+=b>g+5 and g>r+12
            grass+=g>b+8 and g>=r-10
    return sky/n,grass/n,len(colors)

def main():
    p=argparse.ArgumentParser(description=__doc__)
    p.add_argument("frames",nargs="+",type=Path)
    args=p.parse_args()
    for frame in args.frames:
        cyan,grass,colors=measured(frame)
        if cyan>.20 or grass<.45 or colors<60:
            p.exit(1,f"FAIL {frame.name}: exposed/blank frontier, cyan {cyan:.1%}, ground {grass:.1%}, colors {colors}\n")
        print(f"PASS {frame.name}: restored-camp ground {grass:.1%}, cyan {cyan:.1%}, {colors} colors")
if __name__=="__main__":main()
