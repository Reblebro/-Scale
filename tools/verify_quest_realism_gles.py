#!/usr/bin/env python3
"""Execute the exact Quest GLES3 lab shaders using real software EGL/Mesa."""
import ctypes as C
import os
import re
from pathlib import Path

os.environ.setdefault("EGL_PLATFORM","surfaceless")
os.environ.setdefault("MESA_SHADER_CACHE_DISABLE","1")
egl=C.CDLL("libEGL.so.1")
gles=C.CDLL("libGLESv2.so.2")
P=C.c_void_p;I=C.c_int;U=C.c_uint

def bind(lib,name,result,*args):
    fn=getattr(lib,name);fn.restype=result;fn.argtypes=list(args);return fn

display=bind(egl,"eglGetDisplay",P,P)(None)
major=I();minor=I()
assert bind(egl,"eglInitialize",U,P,C.POINTER(I),C.POINTER(I))(display,C.byref(major),C.byref(minor))
assert bind(egl,"eglBindAPI",U,U)(0x30A0)
attrs=(I*9)(0x3033,1,0x3040,0x40,0x3024,8,0x3021,8,0x3038)
config=P();count=I()
assert bind(egl,"eglChooseConfig",U,P,C.POINTER(I),C.POINTER(P),I,C.POINTER(I))(display,attrs,C.byref(config),1,C.byref(count)) and count.value
ctx=bind(egl,"eglCreateContext",P,P,P,P,C.POINTER(I))(display,config,None,(I*3)(0x3098,3,0x3038))
surface=bind(egl,"eglCreatePbufferSurface",P,P,P,C.POINTER(I))(display,config,(I*5)(0x3057,32,0x3056,32,0x3038))
assert ctx and surface and bind(egl,"eglMakeCurrent",U,P,P,P,P)(display,surface,surface,ctx)
source=(Path(__file__).resolve().parents[1]/"src/quest-realism-gles.hpp").read_text()
codes=re.findall(r'R"GLES\((.*?)\)GLES"',source,re.S)
assert len(codes)==4
def compile_pair(codes):
    shaders=[]
    for kind,code in zip((0x8B31,0x8B30),codes):
        shader=bind(gles,"glCreateShader",U,U)(kind)
        data=C.c_char_p(code.encode())
        bind(gles,"glShaderSource",None,U,I,C.POINTER(C.c_char_p),P)(shader,1,C.byref(data),None)
        bind(gles,"glCompileShader",None,U)(shader)
        ok=I();bind(gles,"glGetShaderiv",None,U,U,C.POINTER(I))(shader,0x8B81,C.byref(ok))
        if not ok.value:
            error=C.create_string_buffer(4096);bind(gles,"glGetShaderInfoLog",None,U,I,P,P)(shader,len(error),None,error)
            raise RuntimeError(error.value.decode())
        shaders.append(shader)
    program=bind(gles,"glCreateProgram",U)()
    for shader in shaders:bind(gles,"glAttachShader",None,U,U)(program,shader)
    bind(gles,"glLinkProgram",None,U)(program)
    ok=I();bind(gles,"glGetProgramiv",None,U,U,C.POINTER(I))(program,0x8B82,C.byref(ok))
    assert ok.value,"GLES link failed"
    return program
world=compile_pair(codes[:2])
sky=compile_pair(codes[2:])
bind(gles,"glUseProgram",None,U)(sky)
def loc(name):return bind(gles,"glGetUniformLocation",I,U,C.c_char_p)(sky,name.encode())
F=C.c_float
bind(gles,"glUniform4f",None,I,F,F,F,F)(loc("tangents"),-1.,1.,-.7,.7)
for name,xyz in (("forwardRay",(0.,0.,-1.)),("rightRay",(1.,0.,0.)),("upRay",(0.,1.,0.))):
    bind(gles,"glUniform3f",None,I,F,F,F)(loc(name),*xyz)
bind(gles,"glViewport",None,I,I,I,I)(0,0,32,32)
vao=U();bind(gles,"glGenVertexArrays",None,I,C.POINTER(U))(1,C.byref(vao))
bind(gles,"glBindVertexArray",None,U)(vao)
bind(gles,"glDrawArrays",None,U,I,I)(4,0,3)
pixels=(C.c_ubyte*(32*32*4))()
bind(gles,"glReadPixels",None,I,I,I,I,U,U,P)(0,0,32,32,0x1908,0x1401,pixels)
colors={tuple(pixels[i:i+3]) for i in range(0,len(pixels),4)}
assert len(colors)>30, f"flat sky: {len(colors)} colors"
assert bind(gles,"glGetError",U)()==0
print(f"PASS Quest exact GLES3 world/water and sky compile + link; sky actual readback {len(colors)} colors (software EGL, not HMD)")

# Test actual fragment readback against the same compiled Quest lab program.
# Render a known planar patch in world coordinates; this is not HMD gameplay.
bind(gles,"glUseProgram",None,U)(world)
def worldloc(name):
    location=bind(gles,"glGetUniformLocation",I,U,C.c_char_p)(world,name.encode())
    assert location>=0,name
    return location
u1f=bind(gles,"glUniform1f",None,I,F)
u1i=bind(gles,"glUniform1i",None,I,I)
u3f=bind(gles,"glUniform3f",None,I,F,F,F)
u4m=bind(gles,"glUniformMatrix4fv",None,I,I,U,C.POINTER(F))
attrib=bind(gles,"glVertexAttribPointer",None,U,I,U,U,I,P)
enable=bind(gles,"glEnableVertexAttribArray",None,U)
vbo=U();bind(gles,"glGenBuffers",None,I,C.POINTER(U))(1,C.byref(vbo))
bind(gles,"glBindBuffer",None,U,U)(0x8892,vbo)
for idx in (0,1):
    enable(idx);attrib(idx,3,0x1406,0,24,P(12*idx))

def patch(mode,tint,eye,scale=1.,inv=1.,opacity=0.,blend=False):
    data=(F*18)(-scale,-scale,0.,*tint,3*scale,-scale,0.,*tint,-scale,3*scale,0.,*tint)
    bind(gles,"glBufferData",None,U,C.c_ssize_t,P,U)(0x8892,C.sizeof(data),data,0x88E4)
    u4m(worldloc("m"),1,0,(F*16)(1/scale,0,0,0,0,1/scale,0,0,0,0,1,0,0,0,0,1))
    u1i(worldloc("materialMode"),mode)
    u3f(worldloc("eye"),*eye)
    for k,v in (("fogRadius",0.),("wet",0.),("dread",0.),("witnessInvScale",inv),("faunaShadowOpacity",opacity)):
        u1f(worldloc(k),v)
    bind(gles,"glClearColor",None,F,F,F,F)(.6,.6,.6,1.)
    bind(gles,"glClear",None,U)(0x4000)
    if blend:
        bind(gles,"glEnable",None,U)(0x0BE2)
        bind(gles,"glBlendFunc",None,U,U)(0x0302,0x0303)
    else:bind(gles,"glDisable",None,U)(0x0BE2)
    bind(gles,"glDrawArrays",None,U,I,I)(4,0,3)
    bind(gles,"glReadPixels",None,I,I,I,I,U,U,P)(0,0,32,32,0x1908,0x1401,pixels)
    assert bind(gles,"glGetError",U)()==0
    return tuple(pixels[(16*32+16)*4:(16*32+16)*4+4]), {tuple(pixels[i:i+4]) for i in range(0,len(pixels),4)}

# Each case uses the actual unchanged shader in a deterministic offscreen draw.
for label,tint,channel in (("leaf",(.13,.44,.08),1),("amber",(.62,.24,.04),0)):
    a,_=patch(3,tint,(.45,.82,.35))
    b,_=patch(3,tint,(-.45,-.82,-.35))
    assert b[channel]>=a[channel]+45 and b[0]+b[1]>a[0]+a[1]+50,(label,a,b)
    print("PASS SSS forward/backlight",label,a,b)
for m in (4,5):
    macro,_=patch(m,(.40,.19,.09),(1.,0.,.2))
    at_cm,_=patch(m,(.40,.19,.09),(1.,0.,.2),inv=64.)
    at_mm,_=patch(m,(.40,.19,.09),(1.,0.,.2),inv=1024.)
    chroma=lambda c:max(c[:3])-min(c[:3])
    assert chroma(macro)>30 and chroma(at_cm)<chroma(macro)*.35 and chroma(at_mm)<chroma(macro)*.35
    assert macro[3]==at_cm[3]==at_mm[3]
    print("PASS Witness macro/2.34cm/1.46mm lab mode",m,macro,at_cm,at_mm)
front,fa=patch(7,(.4,.22,.12),(0.,0.,.002),scale=.0004)
grazing,ga=patch(7,(.4,.22,.12),(.002,0.,.00004),scale=.0004)
control,ca=patch(1,(.4,.22,.12),(0.,0.,.002),scale=.0004)
assert len(fa)>=8 and len(fa)>len(ca)+5,(len(fa),len(ca))
assert sum(grazing[:3])>sum(front[:3])+5,(front,grazing)
print("PASS fauna pore variation and grazing rim",front,grazing,control,len(fa),len(ga),len(ca))
samples=[]
for op in (0.,.2,.65,1.):
    raw=patch(6,(1.,1.,1.),(0.,0.,1.),opacity=op)[0]
    blended=patch(6,(1.,1.,1.),(0.,0.,1.),opacity=op,blend=True)[0]
    assert abs(raw[3]-round(min(op,.83)*255))<=2,(op,raw)
    samples.append(blended[0])
    print("PASS shadow opacity and blending",op,raw,blended)
assert samples[0]>=150 and all(a-b>=15 for a,b in zip(samples,samples[1:])),samples
print("PASS Quest lab material readback: leaf, amber, Witness, fauna, blended contact shadow (software EGL; not physical Quest)")
