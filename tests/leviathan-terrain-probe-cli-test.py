"""Exercise actual seeded terrain probe controls, not an alternate solver."""
import pathlib
import re
import subprocess
import sys

exe = pathlib.Path(sys.argv[1]).resolve()
def run(commands):
    p = subprocess.run([str(exe)], input="\n".join(commands + ["quit", ""]),
                       text=True, capture_output=True, timeout=45, check=True)
    return p.stdout

def states(text):
    pattern = (r"TERRAIN ticks=(\d+) discarded=(\d+) wet_cells=(\d+) "
               r"position=([^ \n]+) ([^ \n]+) ([^ \n]+) "
               r"velocity=([^ \n]+) ([^ \n]+) ([^ \n]+) "
               r"work_J=([^ \n]+) divergence=([^ \n]+) reject=(\d+)")
    matches = re.findall(pattern, text)
    assert matches, text
    return matches

commands = ["thrust 1 0 0", "run 8", "coast", "run 2",
            "thrust -1 0 0", "run 8"]
output = run(commands)
s = states(output)
assert len(s) == 4, output
assert [int(x[0]) for x in s] == [0,24,30,54], output
assert all(x[1] == "0" and x[11] == "0" and float(x[10]) <= 1e-8 for x in s), output
assert float(s[1][3]) > float(s[0][3]) and float(s[1][6]) > 0, output
assert float(s[2][6]) < float(s[1][6]), output  # passive drag during coast
assert float(s[3][6]) < float(s[2][6]), output  # opposing thrust slows probe
assert float(s[3][9]) >= float(s[1][9]), output
assert s == states(run(commands)), "repeat changed physical state"
reset = states(run(commands + ["reset"] + commands))
assert reset[:4] == s and reset[4:] == s, "reset/replay differs"
bad = run(["thrust 1 0 0", "thrust 2 0 0", "run -1", "status junk", "run 8"])
assert bad.count("INVALID") == 3 and states(bad)[-1] == s[1], bad
idle = states(run(["run 8"]))[-1]
assert idle[3:9] == s[0][3:9] and float(idle[9]) == 0, idle
print("PASS terrain CLI thrust, coast, reverse thrust, exact reset/replay and invalid input isolation")
print("CONTROL initial_speed_mps=0 active_speed_mps=" + s[1][6] +
      " coast_speed_mps=" + s[2][6] + " reverse_speed_mps=" + s[3][6])
