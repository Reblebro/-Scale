#!/usr/bin/env python3
"""Verify actual fitted Pulse view-model renders do not clip neon module gems."""
import argparse
from pathlib import Path

def yellow_pixels(path):
    with path.open('rb') as f:
        if f.readline()!=b'P6\n': raise ValueError(f'{path}: not raw RGB')
        w,h=map(int,f.readline().split())
        if f.readline()!=b'255\n': raise ValueError(f'{path}: not RGB8')
        pixels=f.read()
    if len(pixels)!=w*h*3 or w<320 or h<180: raise ValueError(f'{path}: incomplete frame')
    lower=pixels[int(h*.78)*w*3:]
    return sum(r>200 and g>180 and b<155 for r,g,b in zip(lower[::3],lower[1::3],lower[2::3]))

def main():
    p=argparse.ArgumentParser(description=__doc__)
    p.add_argument('frames',nargs='+',type=Path)
    args=p.parse_args()
    for frame in args.frames:
        n=yellow_pixels(frame)
        if n: raise SystemExit(f'FAIL {frame.name}: {n} saturated yellow lower-frame pixels')
        print(f'PASS {frame.name}: no saturated yellow lower-frame pixels')

if __name__=='__main__': main()
