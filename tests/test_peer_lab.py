"""Exercise two exact SDL Peer Lab windows with only local session snapshots."""
import os
from pathlib import Path
import stat
import subprocess
import sys
import tempfile
import time


def relay(source: Path, target: Path, previous: bytes) -> bytes:
    try:
        snapshot = source.read_bytes()
    except FileNotFoundError:
        return previous
    assert len(snapshot) < 65 and snapshot.endswith(b"\n")
    kind, sequence, x, z, buttons = snapshot.split()
    assert kind == b"SCALE1" and int(sequence) > 0
    assert -100000 <= int(x) <= 100000 and -100000 <= int(z) <= 100000
    assert 0 <= int(buttons) <= 3
    if snapshot != previous:
        temp = target.with_suffix(".tmp")
        temp.write_bytes(snapshot)
        os.replace(temp, target)
    return snapshot


def main() -> None:
    binary = str(Path(sys.argv[1]).resolve(strict=True))
    main_game = len(sys.argv) > 2 and sys.argv[2] == "--game"
    env = dict(os.environ, SDL_VIDEODRIVER="dummy", SDL_AUDIODRIVER="dummy")
    with tempfile.TemporaryDirectory() as directory:
        root = Path(directory)
        sides = ("left", "right")
        dirs = [root / side for side in sides]
        for path in dirs:
            path.mkdir(mode=0o700)
        commands = [
            [binary, "--peer-lab", str(path), f"--smoke-{side}"]
            if main_game else [binary, str(path), side]
            for path, side in zip(dirs, sides)
        ]
        children = []
        try:
            for cmd in commands:
                children.append(subprocess.Popen(cmd, env=env, cwd=root, text=True,
                                                  stdout=subprocess.PIPE, stderr=subprocess.PIPE))
            previous = [b"", b""]
            deadline = time.monotonic() + 20
            while any(child.poll() is None for child in children):
                for index, path in enumerate(dirs):
                    previous[index] = relay(path / "local.state", dirs[1-index] / "peer.state",
                                            previous[index])
                if time.monotonic() > deadline:
                    raise TimeoutError("peer lab smoke did not finish")
                time.sleep(0.02)
            for child, side in zip(children, sides):
                out, err = child.communicate(timeout=1)
                assert child.returncode == 0, (side, child.returncode, out, err)
                assert f"Peer Lab {side}: remote pawn received and relay charged" in out
                print(out.strip())
            assert not list(root.rglob("*.save"))
            assert all(not (path / "scale-peer-lab.lock").exists() for path in dirs)
            if os.name != "nt":
                assert all(stat.S_IMODE((path / "local.state").stat().st_mode) == 0o600
                           for path in dirs)
        finally:
            for child in children:
                if child.poll() is None:
                    child.kill()
                    child.wait(timeout=2)


if __name__ == "__main__":
    main()
