#!/usr/bin/env python3
"""Check actual native co-op capture pairs, including matched offline control."""
import argparse
from collections import Counter
from pathlib import Path
from verify_dx_replay_capture import validate

def read_ppm(path):
    with path.open("rb") as f:
        assert f.readline()==b"P6\n", path
        w,h=map(int,f.readline().split())
        assert f.readline()==b"255\n",path
        b=f.read()
        assert len(b)==3*w*h,path
    return w,h,b

def compare(root, suffix=""):
    names=("macro-control","macro-micro","micro-giant","shoulder-giant","shoulder-pair","dismounted","radio-control","radio-walkie","radio-speaker","radio-deep","radio-relay","ui-lobby","ui-loopback","ui-hud","ui-browser","ui-search","ui-host")
    frames={}
    for name in names:
        stem=root/f"frame-coop-{name}.ppm"
        image=root/f"frame-coop-{name}{suffix}.ppm"
        validate(Path(str(stem)+".dxreplay"),image)
        frames[name]=read_ppm(image)
    w,h,a=frames["macro-control"]
    w1,h1,b=frames["macro-micro"]
    if (w,h)!=(w1,h1):raise ValueError("Control and active camera dimensions differ")
    changed=0;center=0
    for y in range(h):
        for x in range(w):
            i=3*(y*w+x)
            if max(abs(a[i+k]-b[i+k]) for k in range(3))>=20:
                changed+=1
                if w//4<=x<3*w//4 and h//4<=y<3*h//4:center+=1
    if changed<12 or center<8:raise ValueError(f"Co-op actor not distinguishable: {changed} changed, {center} central")
    if frames["shoulder-giant"][2]==frames["dismounted"][2]:raise ValueError("Duplicate perspective")
    # Reject the failure mode where the third-person camera clips inside a
    # visor or solid mesh and only HUD/sky edges introduce color variation.
    w2,h2,pair=frames["shoulder-pair"]
    colors=Counter(pair[3*(y*w2+x):3*(y*w2+x)+3]
        for y in range(h2//4,3*h2//4,2) for x in range(w2//4,3*w2//4,2))
    if len(colors)<40 or max(colors.values())>.85*colors.total():
        raise ValueError("Carrier/rider overview is clipped or flat")

    for name in names[7:11]:
        rw,rh,rgb=frames[name]
        patch=Counter(rgb[3*(y*rw+x):3*(y*rw+x)+3] for y in range(rh//4,3*rh//4,2) for x in range(rw//4,3*rw//4,2))
        if len(patch)<50 or max(patch.values())>.9*patch.total(): raise ValueError(f"Invalid radio view: {name}")
    if len({frames[n][2] for n in names[7:11]})!=4: raise ValueError("Radio frames duplicate")
    rw,rh,control=frames["radio-control"]
    ww,wh,walkie=frames["radio-walkie"]
    if (rw,rh)!=(ww,wh): raise ValueError("Radio matched control dimensions differ")
    changes=sum(max(abs(control[i+k]-walkie[i+k]) for k in range(3))>=20 for i in range(0,len(control),3))
    if changes<100: raise ValueError(f"Physical handset not distinguishable: {changes} pixels")
    for name in names[11:]:
        w,h,rgb=frames[name]
        patch=Counter(rgb[3*(y*w+x):3*(y*w+x)+3] for y in range(h//4,3*h//4,2) for x in range(w//4,3*w//4,2))
        if len(patch)<50 or max(patch.values())>.95*patch.total(): raise ValueError(f"Invalid UI capture: {name}")
    if len({frames[n][2] for n in names[11:]})!=6: raise ValueError("UI captures duplicate")
    def ui_changes(a, b):
        w0,h0,da=frames[a];w1,h1,db=frames[b]
        if (w0,h0)!=(w1,h1): raise ValueError(f"UI capture dimensions differ: {a} vs {b}")
        return sum(max(abs(da[i+k]-db[i+k]) for k in range(3))>=20 for i in range(0,len(da),3))
    browser_search=ui_changes("ui-browser","ui-search")
    if browser_search<100: raise ValueError(f"Lobby browser search filter not visible: {browser_search} pixels")
    browser_host=ui_changes("ui-browser","ui-host")
    if browser_host<100: raise ValueError(f"One-click host state not visible: {browser_host} pixels")
    print(f"PASS co-op lobby browser {'WARP' if suffix else 'GL'}: live list, instant search ({browser_search} px), one-click host ({browser_host} px)")
    print(f"PASS co-op UI {'WARP' if suffix else 'GL'}: six native captures")
    print(f"PASS physical radio matched handset: {changes} pixels changed")
    print(f"PASS physical radio {'WARP' if suffix else 'GL'}: four native radio scenes")
    print(f"PASS co-op native {'WARP' if suffix else 'GL'}: six real frames, {changed} control changes >=20 ({center} center)")

if __name__=="__main__":
    p=argparse.ArgumentParser();p.add_argument("folder",type=Path);p.add_argument("--warp",action="store_true");a=p.parse_args()
    compare(a.folder,"-WARP" if a.warp else "")
