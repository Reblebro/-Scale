#!/usr/bin/env python3
"""Compile the same 16 assembled SM5 shader entries with glslang and validate SPIR-V.
This is an independent language/IR check, not a replacement for strict FXC.
"""
import argparse
from pathlib import Path
import re
import subprocess
import tempfile

ROOT=Path(__file__).resolve().parents[1]/"src"
RAW=re.compile(r'R"([^()\\\s]*)\((.*?)\)\1"',re.S)

def source(file, name):
    text=(ROOT/file).read_text()
    start=re.search(r'\b'+re.escape(name)+r'\s*(?:\[\])?\s*=\s*(?=R")',text)
    if not start:
        raise RuntimeError(f"missing literal declaration {file}:{name}")
    pos=start.end();chunks=[]
    while True:
        match=RAW.match(text,pos)
        if not match:
            raise RuntimeError(f"invalid literal sequence {file}:{name}")
        if len(match[2].encode())>12000:
            raise RuntimeError(f"MSVC literal exceeds budget {file}:{name}")
        chunks.append(match[2]);pos=match.end()
        while pos<len(text) and text[pos].isspace():pos+=1
        if text[pos]==";":
            return "".join(chunks)

def main():
    parser=argparse.ArgumentParser()
    parser.add_argument("--glslang",default="glslangValidator")
    parser.add_argument("--validator",default="spirv-val")
    args=parser.parse_args()
    base=source("dx-native.cpp","shaderSource")
    world="#define DX_TRAIL_RADIUS_SQUARED 40.96\n#define DX_FRACTAL_SHARED_GEOLOGY 1\n#define DX_TERRAIN_MATERIAL 1\n"+base
    for file,name in [
        ("dx-world-material-hlsl.hpp","MaterialArrayHlsl"),
        ("dx-fractal-world-hlsl.hpp","WorldMaterialHlsl"),
        ("dx-world-terrain-hlsl.hpp","TerrainMaterialHlsl"),
        ("dx-shadow-packet.hpp","SamplingHlsl"),
        ("dx-fractal-sky-hlsl.hpp","AtmosphereHlsl"),
        ("dx-water-hlsl.hpp","Hlsl"),
        ("dx-colored-bounce.hpp","ShaderHlsl"),
        ("thin-material-scatter.hpp","Shader"),
        ("dx-native.cpp","replayPixelSource"),
    ]:
        world+=source(file,name)
    sky=world+source("dx-fractal-sky-hlsl.hpp","SkyFieldHlsl")+source("dx-native.cpp","replaySkySource")
    shadows=source("dx-shadow-packet.hpp","DepthHlsl")
    hud=source("dx-hud.hpp","Hlsl")
    post=source("dx-postprocess.hpp","ShaderHlsl")
    depth=post+source("dx-postprocess.hpp","DepthResolveHlsl")
    temporal=post+source("dx-postprocess.hpp","TemporalHlsl")
    entries=[
        ("VSMain","vert",base),("PSMain","frag",base),
        ("PSReplay","frag",world),("PSReplayMrt","frag",world),("VSTemporal","vert",world),("PSReplayTemporal","frag",world),
        ("skyVS","vert",sky),("skyPS","frag",sky),("shadowDepthVS","vert",shadows),
        ("hudVS","vert",hud),("hudPS","frag",hud),("postVS","vert",post),("postPS","frag",post),
        ("temporalPS","frag",temporal),("resolveDepthPS","frag",depth),("resolveDepthSurfacePS","frag",depth)]
    with tempfile.TemporaryDirectory(prefix="scale-spirv-") as path:
        dest=Path(path)
        for entry,stage,code in entries:
            hlsl=dest/(entry+".hlsl")
            binary=dest/(entry+".spv")
            hlsl.write_text(code)
            subprocess.run([args.glslang,"-D","-V","--hlsl-iomap","--auto-map-bindings","--auto-map-locations","-S",stage,"-e",entry,"-o",str(binary),str(hlsl)],check=True)
            subprocess.run([args.validator,"--target-env","vulkan1.0",str(binary)],check=True)
            print(f"PASS {entry}: {binary.stat().st_size} bytes SPIR-V",flush=True)
    print(f"PASS {len(entries)}/{len(entries)} assembled HLSL entries compiled and validated")
if __name__=="__main__":
    main()
