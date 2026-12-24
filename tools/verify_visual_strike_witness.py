#!/usr/bin/env python3
"""Matched Witness art evidence: real draw archives, native RGB, no retouching."""
import argparse
import hashlib
import json
from pathlib import Path
from verify_dx_parity_metrics import read_ppm
from verify_dx_replay_capture import validate

SCENES={"witness-detail":10000,"witness-body":4000,"witness-standing":2000,
        "witness-looming-2cm":8000,"witness-looming-mm":8000,"witness-cover":1000}
def verify(root,gl_only=False):
    report={}
    for scene,minimum in SCENES.items():
        before=root/"before"/f"{scene}.ppm.dxreplay"
        after=root/"after"/f"{scene}.ppm.dxreplay"
        a,b=before.read_bytes(),after.read_bytes()
        # For the current v5 fixture archive the first 821 bytes carry
        # camera, projection, lighting, scale and pass state before counts.
        if a[:8]!=b"SCDXRP05" or a[:821]!=b[:821] or a==b:
            raise ValueError(f"Camera/lightstate mismatched, or art unchanged: {scene}")
        result={"before_packet_sha256":hashlib.sha256(a).hexdigest(),
                "after_packet_sha256":hashlib.sha256(b).hexdigest(),
                "matched_view_prefix_sha256":hashlib.sha256(a[:821]).hexdigest()}
        for api,suffix in (("OpenGL",""),) if gl_only else (("OpenGL",""),("WARP","-WARP")):
            x=root/"before"/f"{scene}{suffix}.ppm"; y=root/"after"/f"{scene}{suffix}.ppm"
            validate(before,x);validate(after,y)
            w,h,aa=read_ppm(x);wb,hb,bb=read_ppm(y)
            if (w,h)!=(960,540) or (wb,hb)!=(w,h):raise ValueError("Unexpected portrait view")
            p=list(zip(aa[::3],aa[1::3],aa[2::3]));q=list(zip(bb[::3],bb[1::3],bb[2::3]))
            changed=[i for i,(v,u) in enumerate(zip(p,q)) if max(abs(k-l) for k,l in zip(v,u))>=20]
            if len(changed)<minimum:raise ValueError(f"{api} {scene}: only {len(changed)} changed pixels")
            entry={"changed_20_levels":len(changed),"frame_fraction":len(changed)/(w*h)}
            if scene=="witness-detail":
                roi=[i for i in range(w*h) if 355<=i%w<=580 and 155<=i//w<=270]
                red=lambda c:c[0]>30 and c[0]>2*c[1]+5 and c[0]>2*c[2]+5
                pins=sum(red(q[i]) and not red(p[i]) for i in roi)
                if not 5<=pins<=500:raise ValueError(f"{api}: missing or overbroad crimson pins: {pins}")
                entry["new_crimson_pin_pixels"]=pins
            if "looming" in scene:
                old=sum(max(p[i])-min(p[i]) for i in changed)/len(changed)
                new=sum(max(q[i])-min(q[i]) for i in changed)/len(changed)
                if new>=old*.80:raise ValueError(f"{api} {scene}: dread desaturation missing")
                entry.update(changed_chroma_before=old,changed_chroma_after=new)
            result[api]=entry
        report[scene]=result
    (root/("witness-gl-metrics.json" if gl_only else "witness-native-metrics.json")).write_text(json.dumps(report,indent=2)+"\n")
    print(json.dumps(report,indent=2))

if __name__=="__main__":
    p=argparse.ArgumentParser();p.add_argument("root",type=Path);p.add_argument("--gl-only",action="store_true")
    a=p.parse_args();verify(a.root,a.gl_only)
