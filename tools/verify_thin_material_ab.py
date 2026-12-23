#!/usr/bin/env python3
"""Check actual matched thin-material GL and native WARP capture receipts.
Small isolated subjects occupy <1% of a frame, so count foreground colors
and changed pixels rather than using a generic percent-of-frame threshold.
"""
import hashlib
import json
import sys
from pathlib import Path


def image(path):
    data=path.read_bytes()
    header=b"P6\n640 420\n255\n"
    if not data.startswith(header) or len(data)!=len(header)+640*420*3:
        raise ValueError(f"Bad capture dimensions or length: {path}")
    pixels=data[len(header):]
    if len(set(zip(pixels[::3],pixels[1::3],pixels[2::3])))<12:
        raise ValueError(f"Flat capture: {path}")
    return pixels


def verify(root):
    report={}
    for scene in ('canopy','fern','amber','sap'):
        a=(root/'before'/f'{scene}.dxreplay').read_bytes()
        b=(root/'after'/f'{scene}.dxreplay').read_bytes()
        if a!=b or len(a)<32:
            raise ValueError(f"Changed geometry in {scene}")
        result={'packet_sha256':hashlib.sha256(a).hexdigest()}
        for api,suffix in (('OpenGL',''),('WARP','-WARP')):
            x=image(root/'before'/f'{scene}{suffix}.ppm')
            y=image(root/'after'/f'{scene}{suffix}.ppm')
            changed=sum(x[i:i+3]!=y[i:i+3] for i in range(0,len(x),3))
            if changed<10:
                raise ValueError(f"No measurable matched material response: {scene} {api}")
            result[api]={'changed_pixels':changed,'rgb_mae':sum(abs(u-v) for u,v in zip(x,y))/len(x)}
        report[scene]=result
    (root/'material-metrics.json').write_text(json.dumps(report,indent=2)+'\n')
    print(json.dumps(report,indent=2))

if __name__=='__main__':
    verify(Path(sys.argv[1]))
