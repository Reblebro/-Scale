"""Exercise the actual desktop executable with scripted interactive controls."""
import pathlib
import re
import subprocess
import sys

exe = pathlib.Path(sys.argv[1]).resolve()
def run(commands):
    p = subprocess.run([str(exe)], input="\n".join(commands + ["quit", ""]),
                       text=True, capture_output=True, timeout=30, check=True)
    return p.stdout

def snapshots(text):
    return re.findall(r"STATE ticks=(\d+) discarded=(\d+) rejected=(\d+)\n"
                      r"(human [^\n]+)\n(fish [^\n]+)\n(hull [^\n]+)\n"
                      r"(LAST [^\n]+)", text)

idle = run(["run 80"])
active_commands = ["swim 1.2", "fish 0.6 0", "pilot 0.1 0 0 0 0 0", "run 80"]
active = run(active_commands)
a, b = snapshots(idle)[-1], snapshots(active)[-1]
assert a[:3] == b[:3] == ("240", "0", "0"), (idle, active)
assert all(a[i] != b[i] for i in (3,4,5)), (a,b)
assert "RUN accepted=240 stopped=0" in active
assert re.search(r"LAST work_J human=([\d.e+-]+) fish=([\d.e+-]+) hull=([\d.e+-]+)", b[6])
work = re.findall(r"(?:human|fish|hull)=([\d.e+-]+)", b[6])
assert all(float(v)>0 for v in work), b
assert float(b[6].split("divergence=")[1]) <= 1e-8
assert snapshots(run(active_commands))[-1] == b
reset = run(active_commands + ["reset"] + active_commands)
assert snapshots(reset)[-1] == b
bad = run(["swim 1.2", "fish 0.6 0", "pilot 0.1 0 0 0 0 0",
           "swim 999", "fish -1 0", "pilot 1 0", "run -5", "status junk", "run 80"])
assert bad.count("INVALID") == 5 and snapshots(bad)[-1] == b
coast = run(active_commands + ["coast", "run 1"])
assert snapshots(coast)[-1][:3] == ("243","0","0")
print("PASS interactive controls, idle/active contrast for three actors, reset/replay, invalid-input isolation and coast")
print("\n".join(b[3:]))

# Same actual executable, explicit articulated actor, legacy control preserved.
dynamic_commands=["animal dynamic", "fish 0.6 0", "swim 1.2", "pilot 0.1 0 0 0 0 0", "run 80"]
d=run(dynamic_commands)
s=snapshots(d)[-1]
assert s[:3]==("240","0","0"),d
assert "OK animal dynamic" in d and "RUN accepted=240 stopped=0" in d
assert s[4]!=b[4] and float(re.search(r"fish=([\d.e+-]+)",s[6]).group(1))>0
lines=re.findall(r"ARTICULATION angle_rad=([\d.e+-]+) rate_rad_s=([\d.e+-]+) gap_m=([\d.e+-]+) correction_J=([\d.e+-]+)",d)
assert len(lines)>=2 and abs(float(lines[-1][1]))<=6.3 and float(lines[-1][2])<.008
assert d==run(dynamic_commands)
assert "INVALID" in run(dynamic_commands+["animal point"])
assert snapshots(run(dynamic_commands+["reset"]+active_commands))[-1]==b
print("PASS interactive dynamic animal, actual segment diagnostics, repeatability and mode gate")
print(s[4],lines[-1])
