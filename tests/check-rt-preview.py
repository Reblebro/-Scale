"""Check actual framebuffer output, not only successful shader dispatch."""
import sys
from pathlib import Path
def load(p):
    data=Path(p).read_bytes()
    # Renderer P6 screenshots use three header lines.
    magic,size,maximum,raw=data.split(b'\n',3)
    assert magic==b'P6' and maximum==b'255'
    w,h=map(int,size.split())
    assert len(raw)==w*h*3
    return w,h,raw
w,h,a=load(sys.argv[1])
w2,h2,b=load(sys.argv[2])
assert (w,h)==(w2,h2)
dark=bright=0
for i in range(0,len(a),3):
    d=sum(a[i:i+3])-sum(b[i:i+3])
    dark+=d>=6
    bright+=d<=-6
assert dark>0, 'RTX composition produced no visibly darker pixels'
assert bright<=max(8,dark//10), 'unexpected widespread brightening'
print(f'PASS real framebuffer delta: darkened={dark}, brightened={bright}, total={w*h}')
