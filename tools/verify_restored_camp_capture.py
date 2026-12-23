#!/usr/bin/env python3
"""Fail the actual Page 10 camp witness if its empty cyan frontier reappears.

The cold diagnostic is a render-only roof continuity witness, not an image of
finished art. The warmed OpenGL and WARP captures retain the full palette gate.
"""
from pathlib import Path
import argparse


def measured(path):
    with Path(path).open('rb') as f:
        if f.readline().strip()!=b'P6':raise ValueError('expected native RGB PPM')
        w,h=map(int,f.readline().split())
        if (w,h)!=(1280,720) or f.readline().strip()!=b'255':raise ValueError('unexpected Page 10 camera extent')
        data=f.read()
    if len(data)!=w*h*3:raise ValueError('truncated native capture')
    # Same fixed camera. Test all four areas of the left lower ground ROI;
    # a thin surviving strip must not mask a missing quadrant.
    x0,x1=int(w*.06),int(w*.30)
    y0,y1=int(h*.55),int(h*.85)
    mx,my=(x0+x1)//2,(y0+y1)//2
    colors=set();n=sky=grass=0
    quadrants=[[0,0,0] for _ in range(4)]
    for y in range(y0,y1,2):
        for x in range(x0,x1,2):
            k=3*(y*w+x);r,g,b=data[k:k+3]
            is_sky=b>g+5 and g>r+12
            is_ground=g>b+8 and g>=r-10
            colors.add((r,g,b));n+=1;sky+=is_sky;grass+=is_ground
            q=quadrants[2*(y>=my)+(x>=mx)]
            q[0]+=1;q[1]+=is_sky;q[2]+=is_ground
    # Cold preview may have very few grass shades on software drivers while
    # the rest of the real camera must still be nonblank. Sample across it.
    whole_colors={data[k:k+3] for y in range(0,h,8) for x in range(0,w,8) for k in [3*(y*w+x)]}
    return sky/n,grass/n,len(colors),[(s/c,g/c) for c,s,g in quadrants],len(whole_colors)


def check(frame):
    cyan,grass,colors,quadrants,whole=measured(frame)
    cold=Path(frame).name.endswith('.pulse-streaming.ppm')
    # Same cyan and ground admission for every frame. Cold additionally has
    # a stricter spatial coverage guard and verifies the whole scene palette.
    # A single flat green fill fails; full texture detail remains required in
    # both the warmed native GL and WARP views (original 60-color ROI gate).
    if cold:
        valid=(cyan<=.20 and grass>=.65 and colors>=16 and whole>=60 and
               all(c<=.20 and g>=.65 for c,g in quadrants))
    else:
        valid=cyan<=.20 and grass>=.45 and colors>=60
    return valid,f'{Path(frame).name}: restored-camp {"cold roof continuity" if cold else "full-art ground"}, ground {grass:.1%}, cyan {cyan:.1%}, ROI colors {colors}, whole scene colors {whole}, quadrant ground {min(g for _,g in quadrants):.1%}'


def main():
    p=argparse.ArgumentParser(description=__doc__)
    p.add_argument('frames',nargs='+',type=Path)
    args=p.parse_args();failed=False
    for frame in args.frames:
        try:
            valid,message=check(frame)
        except (OSError,ValueError) as exc:
            valid,message=False,f'{frame.name}: {exc}'
        print(('PASS ' if valid else 'FAIL ')+message)
        failed|=not valid
    if failed:p.exit(1,'Restored-camp image validation failed\n')


if __name__=='__main__':main()
