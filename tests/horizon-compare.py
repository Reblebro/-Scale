from pathlib import Path
import sys
def read(path):
    result={}
    for line in Path(path).read_text().splitlines():
        if line.startswith('WITNESS '):
            fields=line.split()
            result[fields[1]]=dict(x.split('=',1) for x in fields[2:])
    return result
a,b=map(read,sys.argv[1:3])
assert a['physical_site']==b['physical_site'], (a['physical_site'],b['physical_site'])
for key in ('loading','inhabited_loading'):
    print(key)
    for metric in ('avg_fps','low1_fps','p95_ms','p99_ms','worst_ms','total_ms'):
        x,y=float(a[key][metric]),float(b[key][metric])
        print(f'{metric}: {x:.3f} -> {y:.3f}, change {(y/x-1)*100:+.2f}%')
for metric in ('build_ms','batches'):
    x,y=float(a['first_site_remaining'][metric]),float(b['first_site_remaining'][metric])
    print(f'first_site_remaining {metric}: {x:.3f} -> {y:.3f}, change {(y/x-1)*100:+.2f}%')
print('Physical first-site checksum identical. Hosted Mesa software witness, not physical GPU certification.')
