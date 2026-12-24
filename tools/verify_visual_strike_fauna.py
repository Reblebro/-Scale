#!/usr/bin/env python3
"""Real same-view arthropod transformation and isolated contact-shadow A/B."""
import argparse
import hashlib
import json
from pathlib import Path
from verify_dx_parity_metrics import read_ppm
from verify_dx_replay_capture import validate

SCENES={"springtail":9000,"tide-mite":7000,"waymark-mote":1600}
def verify(root,gl_only=False):
    report={}
    for scene,minimum in SCENES.items():
        packets=[root/"before"/f"{scene}.ppm.dxreplay",
                 root/"after"/f"{scene}.ppm.dxreplay",
                 root/"after"/f"{scene}-no-shadow.ppm.dxreplay"]
        a,b,c=(p.read_bytes() for p in packets)
        if a[:8]!=b"SCDXRP05" or a[:821]!=b[:821] or b[:821]!=c[:821] or a==b or b==c:
            raise ValueError(f"Different camera/lighting or absent art/shadow delta: {scene}")
        result={"before_packet_sha256":hashlib.sha256(a).hexdigest(),
                "after_packet_sha256":hashlib.sha256(b).hexdigest(),
                "shadow_disabled_packet_sha256":hashlib.sha256(c).hexdigest(),
                "matched_view_prefix_sha256":hashlib.sha256(a[:821]).hexdigest()}
        for api,suffix in (("OpenGL",""),) if gl_only else (("OpenGL",""),("WARP","-WARP")):
            files=[root/"before"/f"{scene}{suffix}.ppm",root/"after"/f"{scene}{suffix}.ppm",
                    root/"after"/f"{scene}-no-shadow{suffix}.ppm"]
            for packet,im in zip(packets,files):validate(packet,im)
            frames=[read_ppm(im) for im in files]
            if any((w,h)!=(720,540) for w,h,_ in frames):raise ValueError("Unexpected fauna camera")
            p,q,r=[list(zip(rgb[::3],rgb[1::3],rgb[2::3])) for _,_,rgb in frames]
            changed=sum(max(abs(x-y) for x,y in zip(v,u))>=20 for v,u in zip(p,q))
            delta=[(sum(u)-sum(v))/3 for v,u in zip(q,r)]
            dark=sum(d>=7 for d in delta); bright=sum(d<=-7 for d in delta)
            if changed<minimum:raise ValueError(f"{scene} {api} palette/anatomy changed only {changed} pixels")
            if dark<500 or max(delta)<10 or bright>max(20,dark*.025):
                raise ValueError(f"{scene} {api}: contact-only A/B did not produce bounded darkening: {dark} dark/{bright} bright")
            result[api]={"changed_20_levels":changed,"shadow_darkened_7_levels":dark,
                         "shadow_brightened_7_levels":bright,"maximum_darkening":max(delta)}
        report[scene]=result
    (root/("fauna-gl-metrics.json" if gl_only else "fauna-native-metrics.json")).write_text(json.dumps(report,indent=2)+"\n")
    print(json.dumps(report,indent=2))

if __name__=="__main__":
    p=argparse.ArgumentParser();p.add_argument("root",type=Path);p.add_argument("--gl-only",action="store_true")
    a=p.parse_args();verify(a.root,a.gl_only)
