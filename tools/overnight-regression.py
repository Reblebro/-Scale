#!/usr/bin/env python3
"""Disposable native Linux regression runner. Replays exact source tests
against the caller's verified production objects; no installed game or saves.
"""
import argparse
import concurrent.futures
import hashlib
import json
import os
import re
import shutil
import subprocess
from pathlib import Path

ROOT=Path(__file__).resolve().parents[1]
RENDER_DIRS={
    "canopy-light-smoke","close-ground-edge-render","foliage-render-smoke",
    "fractal-host-render","fractal-material-render","goblin-art-smoke",
    "goblin-warfare-smoke","graphics-options-smoke","horror-render-smoke",
    "living-sky-render","micro-flashlight-render","north-portal-smoke",
    "ocean-optics-render","realism-material-smoke","render-command-packet",
    "renderer-hud-regression","renderer-post-steady-regression",
    "renderer-stability-smoke","rifle-art-smoke","scale-detail-smoke",
    "scenic-lighting-gl-smoke","shore-waterline-render",
    "thin-material-scatter-render","trail-lantern-render-smoke",
    "fractured-planet-smoke","input-config-write-test","player-identity-smoke"
}
PREFIX={"fractal-rootheart-art-smoke","vr-openxr-fractal-test"}
WORLD_DIRS={"cpu-campaign-packet","fractal-macro-stone-render","shore-story-smoke"}

def run_command(cmd,cwd,env,log,timeout):
    with log.open("a") as f:
        f.write("$ "+subprocess.list2cmdline([str(x) for x in cmd])+"\n");f.flush()
        try:
            return subprocess.run(cmd,cwd=cwd,env=env,stdout=f,stderr=subprocess.STDOUT,
                                  timeout=timeout,check=False).returncode
        except subprocess.TimeoutExpired:
            f.write(f"\nTIMEOUT {timeout}s\n");return 124

def test_one(src,args,library):
    name=src.stem;out=args.output/name
    out.mkdir(parents=True,exist_ok=True)
    log=out/"receipt.log";log.unlink(missing_ok=True)
    wd=out/"run";wd.mkdir(exist_ok=True)
    for label,target in (("assets",ROOT/"assets"),("src",ROOT/"src"),
                         ("tests",ROOT/"tests"),("tools",ROOT/"tools"),("world",args.world)):
        path=wd/label
        if not path.exists():path.symlink_to(target,target_is_directory=True)
    env=os.environ.copy();env.update(SDL_VIDEODRIVER="offscreen",SDL_AUDIODRIVER="dummy",
        LIBGL_ALWAYS_SOFTWARE="1",LP_NUM_THREADS="2",SCALE_DISABLE_UPDATE_CHECKS="1")
    for key,sub in (("XDG_DATA_HOME","data"),("XDG_CONFIG_HOME","config"),("XDG_CACHE_HOME","cache"),
                    ("XDG_STATE_HOME","state"),("TMPDIR","tmp")):
        d=out/sub;d.mkdir(exist_ok=True);env[key]=str(d)
    obj=out/"test.o";exe=out/"test-bin"
    flags=["c++","-std=c++20","-O2","-pthread","-Wall","-Wextra","-Werror","-Isrc",
           "-I",str(args.openxr),"-Itests/fixtures","-ffunction-sections","-fdata-sections"]
    rc=run_command(flags+["-c",str(src),"-o",str(obj)],ROOT,env,log,180)
    if rc:return dict(name=name,status="compile-failed",exit=rc)
    symbols=subprocess.check_output(["nm","-g",str(obj)],text=True)
    if not re.search(r"\bT main$",symbols,re.M):
        obj.unlink();return dict(name=name,status="syntax-only",exit=0)
    # A static archive pulls exactly the production objects that the test
    # actually needs; most header-only tests need none.
    wrappers=sorted(set(re.findall(r"\b__wrap_([A-Za-z0-9_]+)\(",src.read_text())))
    link=["c++","-pthread","-Wl,--gc-sections",str(obj),str(library)]
    link += ["-Wl,--wrap="+w for w in wrappers]
    link += ["-Wl,-l:libSDL2-2.0.so.0","-o",str(exe)]
    rc=run_command(link,ROOT,env,log,180)
    if rc:return dict(name=name,status="link-failed",exit=rc)
    proof=out/"proof";proof.mkdir(exist_ok=True)
    argv=[]
    if name in RENDER_DIRS:argv=[str(proof)]
    elif name in PREFIX:argv=[str(proof/"capture")]
    elif name in WORLD_DIRS:
        argv=[str(args.world)]
        if name!="shore-story-smoke":argv.append(str(proof))
    elif name=="water-frame-profile":argv=["75"]
    rc=run_command([str(exe)]+argv,wd,env,log,360)
    hash_=hashlib.sha256(exe.read_bytes()).hexdigest()
    result=dict(name=name,status="pass" if rc==0 else "run-failed",exit=rc,sha256=hash_,args=argv)
    if rc==0:
        exe.unlink();obj.unlink()
    return result

def main():
    p=argparse.ArgumentParser()
    p.add_argument("--objects",type=Path,required=True)
    p.add_argument("--world",type=Path,required=True)
    p.add_argument("--openxr",type=Path,required=True)
    p.add_argument("--output",type=Path,required=True)
    p.add_argument("--jobs",type=int,default=3)
    p.add_argument("--only",action="append")
    args=p.parse_args()
    for n in ("objects","world","openxr","output"):setattr(args,n,getattr(args,n).resolve())
    if not args.world.is_dir() or not args.openxr.is_dir():
        p.error("verified world and OpenXR include directories required")
    args.output.mkdir(parents=True,exist_ok=True)
    library=args.output/"production.a"
    objs=sorted(x for x in args.objects.glob("*.o") if x.name!="main.o")
    if not objs:raise SystemExit("No verified production objects")
    library.unlink(missing_ok=True);subprocess.check_call(["ar","rcs",str(library),*[str(x) for x in objs]])
    tests=sorted(ROOT.joinpath("tests").glob("*.cpp"))
    if args.only:
        missing=set(args.only)-{x.stem for x in tests}
        if missing:p.error("unknown test names: "+", ".join(sorted(missing)))
        tests=[x for x in tests if x.stem in args.only]
    if not tests:p.error("no selected tests")
    # Retain exact inventory and object provenance for each invocation,
    # independently of earlier attempts in results.jsonl.
    provenance={"source_tests":{x.name:hashlib.sha256(x.read_bytes()).hexdigest() for x in tests},
                "objects":{x.name:hashlib.sha256(x.read_bytes()).hexdigest() for x in objs}}
    with (args.output/"invocations.jsonl").open("a") as f:
        f.write(json.dumps(provenance,sort_keys=True)+"\n")
    receipts=args.output/"results.jsonl"
    current={}
    with receipts.open("a") as f, concurrent.futures.ThreadPoolExecutor(max_workers=max(1,min(args.jobs,6))) as pool:
        jobs={pool.submit(test_one,t,args,library):t for t in tests}
        for future in concurrent.futures.as_completed(jobs):
            try:result=future.result()
            except Exception as e:result=dict(name=jobs[future].stem,status="runner-error",error=str(e),exit=-1)
            current[result["name"]]=result
            f.write(json.dumps(result)+"\n");f.flush();print(result["name"],result["status"],flush=True)
    # Most recent attempt per source is authoritative.
    if set(current)!={x.stem for x in tests}:
        raise SystemExit("incomplete current test inventory")
    state=current
    counts={s:sum(r["status"]==s for r in state.values()) for s in sorted({r["status"] for r in state.values()})}
    print(json.dumps(counts,sort_keys=True))
    if any(r["status"] not in {"pass","syntax-only"} for r in state.values()):raise SystemExit(1)
if __name__=="__main__":main()
