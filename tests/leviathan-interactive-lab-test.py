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

# Matched two-second actual-executable comparison: the only control
# difference is attaching the passenger. Both share the same active fish,
# initial geometry, motor command and physical water field.
controls=["fish 0.6 0","pilot 0.1 0 0 0 0 0","run 80"]
unloaded=run(["dock"]+controls)
loaded=run(["dock","attach"]+controls)
u,l=snapshots(unloaded)[-1],snapshots(loaded)[-1]
assert u[:3]==l[:3]==("240","0","0"),(unloaded,loaded)
assert passengers(loaded)[-1][0]==1 and passengers(unloaded)[-1][0]==0
def forward_speed(snapshot,actor_index):
    return -float(snapshot[actor_index].split()[-2])
loaded_speed=forward_speed(l,5)
unloaded_speed=forward_speed(u,5)
assert 0 < loaded_speed < unloaded_speed, (loaded,unloaded)
assert float(re.findall(r"fish=([\d.e+-]+)",l[6])[0])>0
assert snapshots(run(["dock","attach"]+controls))[-1]==l
assert passengers(loaded)[-1][1]<=.002
print("PASS 240-tick loaded/unloaded hull comparison with actual active fish, exact repeat")
print(f"LOADING loaded_m_s={loaded_speed:.12g} unloaded_m_s={unloaded_speed:.12g} gap_m={passengers(loaded)[-1][1]:.12g}")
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

# New composed mode: an articulated animal shares water with the human-hull
# joint. Verify attachment changes actual hull speed, not just a UI flag.
commands=["dock","animal dynamic","fish 0.6 0","pilot 0.1 0 0 0 0 0","run 80"]
loaded_dynamic=run(commands[:2]+["attach"]+commands[2:])
free_dynamic=run(commands)
ld,fd=snapshots(loaded_dynamic)[-1],snapshots(free_dynamic)[-1]
assert ld[:3]==fd[:3]==("240","0","0"), (loaded_dynamic,free_dynamic)
assert passengers(loaded_dynamic)[-1][0]==1
assert 0<forward_speed(ld,5)<forward_speed(fd,5)
assert float(re.search(r"fish=([\\d.e+-]+)",ld[6]).group(1))>0
assert "ARTICULATION" in loaded_dynamic and loaded_dynamic==run(commands[:2]+["attach"]+commands[2:])
assert passengers(loaded_dynamic)[-1][1]<=.002
released=run(commands[:2]+["attach"]+commands[2:]+["detach","swim 1.2","run 1"])
assert snapshots(released)[-1][:3]==("243","0","0") and passengers(released)[-1][0]==0
assert float(re.search(r"human=([\\d.e+-]+)",snapshots(released)[-1][6]).group(1))>0
print(f"EXPEDITION dynamic loaded={forward_speed(ld,5):.12g} unloaded={forward_speed(fd,5):.12g} gap={passengers(loaded_dynamic)[-1][1]:.12g}")

# Sealed terrain mode is a separate domain; no collocated load deposition.
reef=subprocess.run([str(exe),"--reef"], input="fish .8 .5\nrun 20\nstatus\nquit\n",
                    text=True,capture_output=True,timeout=30,check=True).stdout
assert "RUN accepted=60 stopped=0" in reef,reef
assert "REEF ticks=60" in reef and "wet_cells=800" in reef,reef
print("PASS actual canonical terrain reef mode")
print(reef)
