#!/usr/bin/env python3
"""Bind the completed three-stage native visual proof to an exact candidate.

Only genuine native readbacks are accepted. Re-run existing visual gates
without weakening thresholds, and retain hashes of the exact input frames,
raw replay packets, metrics and WARP package. WARP is not hardware FPS.
"""
import argparse
import hashlib
import json
import os
from pathlib import Path
import subprocess

from verify_visual_strike_material import verify as material
from verify_visual_strike_witness import verify as witness, SCENES as WITNESS
from verify_visual_strike_fauna import verify as fauna, SCENES as FAUNA
from verify_dx_parity_metrics import BASELINE

GROUPS=(
    ("material",("canopy","fern","amber","sap"),".dxreplay",
     "visual-native-metrics.json",material,"6e75256983ced3947186782d904df028a6cf12a5"),
    ("witness-strike",tuple(WITNESS),".ppm.dxreplay",
     "witness-native-metrics.json",witness,"1094385a1646af6388d5d1e81a733cd09b0f05c0"),
    ("fauna-strike",tuple(FAUNA),".ppm.dxreplay",
     "fauna-native-metrics.json",fauna,"beb6e1b2deddcd31d40db164bfec6b51d67e6fad"),
)

def digest(path):
    h=hashlib.sha256()
    with path.open("rb") as fh:
        for chunk in iter(lambda:fh.read(1024*1024),b""):
            h.update(chunk)
    if path.stat().st_size==0:
        raise ValueError(f"empty visual evidence: {path}")
    return {"sha256":h.hexdigest(),"bytes":path.stat().st_size}

def build(root,source,package):
    report={"schema":1,"candidate_commit":source,"windows_warp_package":digest(package),
            "renderer_note":"OpenGL native / D3D12 WARP software readbacks; not physical GPU or HMD",
            "groups":{}}
    for group,scenes,packet_suffix,metrics_name,gate,base in GROUPS:
        folder=root/group
        metrics_path=folder/metrics_name
        previous=json.loads(metrics_path.read_text())
        if set(previous)!=set(scenes):
            raise ValueError(f"{group}: wrong or missing scene membership")
        for scene in scenes:
            if not {"OpenGL","WARP"}.issubset(previous[scene]):
                raise ValueError(f"{group}/{scene}: both native renderers required")
        # Independently recompute all three native gates from exact archived inputs.
        gate(folder)
        if json.loads(metrics_path.read_text())!=previous:
            raise ValueError(f"{group}: archived metrics do not reproduce")
        receipts={metrics_name:digest(metrics_path)}
        per_renderer={"OpenGL":set(),"WARP":set()}
        for side in ("before","after"):
            required=list(scenes)
            if group=="fauna-strike" and side=="after":
                required += [f"{scene}-no-shadow" for scene in scenes]
            for scene in required:
                packet=f"{side}/{scene}{packet_suffix}"
                receipts[packet]=digest(folder/packet)
                for renderer,suffix in (("OpenGL",""),("WARP","-WARP")):
                    name=f"{side}/{scene}{suffix}.ppm"
                    receipt=digest(folder/name)
                    if receipt["sha256"] in per_renderer[renderer]:
                        raise ValueError(f"{group}/{renderer}: duplicate native frame {name}")
                    per_renderer[renderer].add(receipt["sha256"])
                    receipts[name]=receipt
        report["groups"][group]={"base_commit":base,"scenes":list(scenes),"files":receipts}
    parity=root/"metrics.json"
    if set(json.loads(parity.read_text()))!=set(BASELINE):
        raise ValueError("full six-scene desktop parity missing")
    report["six_scene_metrics"]=digest(parity)
    report["ocean_metrics"]=digest(root/"weather"/"ocean-metrics.json")
    return report

def main():
    parser=argparse.ArgumentParser()
    parser.add_argument("root",type=Path)
    parser.add_argument("--source",required=True)
    parser.add_argument("--package",type=Path,required=True)
    parser.add_argument("--output",type=Path,required=True)
    args=parser.parse_args()
    actual=subprocess.check_output(["git","rev-parse","HEAD"],text=True).strip()
    if actual!=args.source or os.environ.get("GITHUB_SHA",actual)!=actual:
        raise ValueError("candidate source identity mismatch")
    report=build(args.root,actual,args.package)
    args.output.write_text(json.dumps(report,indent=2,sort_keys=True)+"\n")
    frames=sum(sum(name.endswith(".ppm") for name in g["files"]) for g in report["groups"].values())
    print(f"PASS cumulative exact native evidence ledger: {frames} frames, 13 scene pairs, both GL and WARP, 3 isolated no-shadow pairs; {actual}")

if __name__=="__main__": main()
