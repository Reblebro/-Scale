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

# Actual executable: exterior passenger is carried through the common
# human/hull/animal/water tick. The dock command is an explicit scenario reset,
# not a teleport performed by attachment.
def passengers(text):
    return [(int(a),float(g),float(j),float(e)) for a,g,j,e in
            re.findall(r"PASSENGER attached=(\d+) gap_m=([\d.e+-]+) impulse_Ns=([\d.e+-]+) loss_J=([\d.e+-]+)",text)]
ride = run(["dock","attach","pilot 0.1 0 0 0 0 0","run 20","detach","coast","run 1"])
ps = passengers(ride)
assert any(a==1 and 0<=g<=.002 and j>0 and e>=0 for a,g,j,e in ps), ride
assert ps[-1][0]==0 and snapshots(ride)[-1][:3]==("63","0","0"), ride
# Remote laboratory pilot is unchanged, but attachment is rejected when
# the person is outside the port. No accepted tick or actor displacement.
remote = run(["attach","run 1"])
assert "RUN accepted=0 stopped=1" in remote and passengers(remote)[-1][0]==0, remote
assert snapshots(remote)[0][3:6]==snapshots(remote)[-1][3:6],remote
# Detach is a one-shot action and the normal swim path resumes.
release = run(["dock","attach","pilot 0.1 0 0 0 0 0","run 20","detach","swim 1.2","run 1"])
assert passengers(release)[-1][0]==0 and snapshots(release)[-1][:3]==("63","0","0"),release
assert float(re.findall(r"human=([\d.e+-]+)",snapshots(release)[-1][6])[0])>0,release
print("PASS interactive attach, shared powered ride, release, and remote rejection")
print(ride)

# The canonical bed mode is user-visible in the executable, rather than
# only in a standalone C++ witness. It must actually record an impulse.
bed = run(["bed", "pilot 0.3 0 0 0 0 0", "fish 0.6 0", "run 1"])
rows = re.findall(r"BED enabled=(\d+) impulses=(\d+) penetration_m=([\d.e+-]+) anchor_Ns=([\d.e+-]+)", bed)
assert rows and rows[-1][0] == "1" and int(rows[-1][1]) > 0 and float(rows[-1][3]) > 0, bed
assert int(snapshots(bed)[-1][0]) >= 1, bed
assert float(rows[-1][2]) <= 1e-8, bed
# Reset restores normal tank behavior and removes the terrain mode.
after_bed = run(["bed", "run 1", "reset"] + active_commands)
assert snapshots(after_bed)[-1] == b, after_bed
print("PASS interactive canonical hull bed contact and reset isolation")
print(bed)
