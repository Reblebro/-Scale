#!/usr/bin/env python3
"""Matched native fixture transformation, measuring subject not empty sky."""
import argparse
import collections
import hashlib
import json
from pathlib import Path

from verify_thin_material_ab import image

def verify(root, gl_only=False):
    report={}
    for scene in ('canopy','fern','amber','sap'):
        b=(root/'before'/f'{scene}.dxreplay').read_bytes()
        a=(root/'after'/f'{scene}.dxreplay').read_bytes()
        if a!=b or len(a)<32:
            raise ValueError(f'Geometry/camera mismatch in {scene}')
        result={'packet_sha256':hashlib.sha256(a).hexdigest()}
        for api,suffix in [('OpenGL','')]+([] if gl_only else [('WARP','-WARP')]):
            x=image(root/'before'/f'{scene}{suffix}.ppm')
            y=image(root/'after'/f'{scene}{suffix}.ppm')
            pixels=list(zip(x[::3],x[1::3],x[2::3]))
            other=list(zip(y[::3],y[1::3],y[2::3]))
            sky=collections.Counter(pixels).most_common(1)[0][0]
            mask=[i for i,p in enumerate(pixels) if max(abs(v-u) for u,v in zip(sky,p))>10]
            if not mask:
                raise ValueError(f'No foreground for {scene} {api}')
            delta=[max(abs(u-v) for u,v in zip(pixels[i],other[i])) for i in mask]
            visible=sum(d>=20 for d in delta)
            fraction=visible/len(mask)
            # The isolated subjects are tiny; require both a visible count and
            # a substantial channel-level change on the actual subject.
            if visible<100 or fraction<.045:
                raise ValueError(f'No dramatic foreground change in {scene} {api}: {visible}/{len(mask)}')
            result[api]={'foreground_pixels':len(mask),'changed_20_levels':visible,'changed_fraction':fraction,
                         'foreground_mean_max_delta':sum(delta)/len(delta)}
        report[scene]=result
    (root/('visual-gl-metrics.json' if gl_only else 'visual-native-metrics.json')).write_text(json.dumps(report,indent=2)+'\n')
    print(json.dumps(report,indent=2))

if __name__=='__main__':
    p=argparse.ArgumentParser();p.add_argument('root',type=Path);p.add_argument('--gl-only',action='store_true')
    a=p.parse_args();verify(a.root,a.gl_only)
