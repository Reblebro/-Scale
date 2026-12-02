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
        change=f'{(y/x-1)*100:+.2f}%' if x else 'n/a'
        print(f'{metric}: {x:.3f} -> {y:.3f}, change {change}')
    for metric in ('construction_cpu_ms','npc_cpu_ms','draw_submission_ms','finish_wait_ms'):
        x,y=float(a['phases_'+key][metric]),float(b['phases_'+key][metric])
        change=f'{(y/x-1)*100:+.2f}%' if x else 'n/a'
        print(f'{metric}: {x:.3f} -> {y:.3f}, change {change}')
for metric in ('first_site_wall_ms','first_site_frame','batches'):
    x,y=float(a['first_site_remaining'][metric]),float(b['first_site_remaining'][metric])
    change=f'{(y/x-1)*100:+.2f}%' if x>0 else 'n/a'
    print(f'first_site {metric}: {x:.3f} -> {y:.3f}, change {change}')
print('Physical first-site checksum identical. Hosted Mesa software witness, not physical GPU certification.')
