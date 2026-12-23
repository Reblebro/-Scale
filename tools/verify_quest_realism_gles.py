#!/usr/bin/env python3
"""Compile and link the exact Quest GLES3 lab shaders using real EGL/Mesa."""
import ctypes as C
import os
import re
from pathlib import Path

os.environ.setdefault("EGL_PLATFORM","surfaceless")
egl=C.CDLL("libEGL.so.1")
gles=C.CDLL("libGLESv2.so.2")
P=C.c_void_p;I=C.c_int;U=C.c_uint

def bind(lib,name,result,*args):
    fn=getattr(lib,name);fn.restype=result;fn.argtypes=list(args);return fn

display=bind(egl,"eglGetDisplay",P,P)(None)
major=I();minor=I()
assert bind(egl,"eglInitialize",U,P,C.POINTER(I),C.POINTER(I))(display,C.byref(major),C.byref(minor))
assert bind(egl,"eglBindAPI",U,U)(0x30A0)
attrs=(I*7)(0x3033,1,0x3040,0x40,0x3024,8,0x3038)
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
compile_pair(codes[:2])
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
