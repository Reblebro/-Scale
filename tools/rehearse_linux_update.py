#!/usr/bin/env python3
"""Rehearse an installed Linux update with the shipped launcher and local bytes.

Run on Linux with Python, flock, SDL2 and a software OpenGL driver (or Xvfb).
The actual release lookup, verified ZIP processing, activation and launch
scripts run unchanged. Only their Python HTTP transport is replaced; no real
release, established install, user profile, or save is modified.
"""
import argparse
from hashlib import file_digest
import json
import os
from pathlib import Path
import re
import shlex
import shutil
import subprocess
import tempfile
import time
from zipfile import ZipFile

ROOT = "https://api.github.com/repos/Reblebro/-Scale"
CATALOG = ROOT + "/releases?per_page=100"
LATEST = ROOT + "/releases/latest"
FIXTURE = r"""
import io
import json
import os
from pathlib import Path
import urllib.request
import time

fixture = Path(os.environ["SCALE_REHEARSAL_FIXTURE"])
cfg = json.loads((fixture / "scenario.json").read_text())

def fixture_open(request, *args, **kwargs):
    url = request if isinstance(request, str) else request.full_url
    label = cfg["phase"]
    if url == cfg["latest"]:
        return io.BytesIO(json.dumps(cfg["metadata"]).encode())
    if url == cfg["catalog"]:
        return io.BytesIO(json.dumps([cfg["metadata"]]).encode())
    if url == cfg["asset_url"] and label == "stable":
        if os.getenv("SCALE_MENU_PROOF_LOG"):
            import sys
            if "--menu-check" not in sys.argv:
                raise OSError("Only the live picker may fetch this test update")
            (fixture / "menu-downloaded.txt").write_text("menu-check\n")
            for _ in range(400):
                if Path(os.environ["SCALE_MENU_PROOF_LOG"]).is_file():
                    break
                time.sleep(.05)
            else:
                raise OSError("Baseline game never reached its event loop")
        with (fixture / "asset-reads.txt").open("a") as fd:
            fd.write("candidate\n")
        return open(cfg["asset_path"], "rb")
    raise OSError("Update rehearsal refused a request outside its local fixture")

urllib.request.urlopen = fixture_open
"""


def digest(path):
    with path.open("rb") as f:
        return file_digest(f, "sha256").hexdigest()


def require(ok, why):
    if not ok:
        raise RuntimeError(why)


def await_state(path, expect, name):
    end = time.monotonic() + 100
    while time.monotonic() < end:
        got = path.read_text().strip() if path.exists() else ""
        if got == expect:
            return
        if got in {"update-failed", "activation-failed", "blocked-release", "offline"}:
            raise RuntimeError(f"{name} reported {got}")
        time.sleep(.10)
    raise RuntimeError(f"{name}: timed out waiting for {expect!r}; got {got!r}")


def main():
    p = argparse.ArgumentParser(description=__doc__)
    p.add_argument("--baseline", type=Path, required=True)
    p.add_argument("--baseline-sha256", required=True, help="Expected official bootstrap digest")
    p.add_argument("--baseline-channel", choices=("stable","preview"), default="stable")
    p.add_argument("--candidate", type=Path, required=True, help="Locally built stable-channel update ZIP")
    p.add_argument("--candidate-sha256", required=True, help="Digest of the exact tested update archive")
    mode = p.add_mutually_exclusive_group()
    mode.add_argument("--menu-restart", action="store_true", help="Exercise discovery and safe relaunch from the real picker")
    mode.add_argument("--failure-first", action="store_true", help="Exercise actual early boot failure and rollback")
    args = p.parse_args()
    baseline, candidate = (v.resolve() for v in (args.baseline, args.candidate))
    for path, expected in ((baseline, args.baseline_sha256), (candidate, args.candidate_sha256)):
        require(re.fullmatch(r"[0-9a-f]{64}", expected) and digest(path) == expected, f"Archive digest mismatch: {path.name}")
    require(shutil.which("flock"), "Linux flock is required to exercise the real launcher")
    with ZipFile(baseline) as old, ZipFile(candidate) as new:
        old_id = json.loads(old.read("scale-update.json"))
        new_id = json.loads(new.read("scale-update.json"))
        tag = new_id.get("version", "")
        require(re.fullmatch(r"v[0-9]+\.[0-9]+\.[0-9]+", tag), "Not an exact stable version")
        require(re.fullmatch(r"v[0-9]+\.[0-9]+\.[0-9]+", old_id.get("version", "")), "Invalid baseline version")
        require(tuple(map(int, tag[1:].split("."))) > tuple(map(int, old_id["version"][1:].split("."))), "Candidate must be newer")
        require(old_id["channel"] == args.baseline_channel and new_id["channel"] == "stable" and
                old_id["world"] == "bundled" and new_id["world"] == "inherit",
                "Expected the selected bootstrap channel and a stable terrain-reuse update")
        asset = f"Scale-{tag}-Linux-x64-update.zip"
        with tempfile.TemporaryDirectory(prefix="scale-update-rehearsal-") as tmp:
            work = Path(tmp)
            install, data, fixture = (work / name for name in ("install", "data", "fixture"))
            install.mkdir()
            old.extractall(install)
            for executable in ("Play-!Scale.sh", "scale-frontier"):
                (install / executable).chmod(0o755)
            save_dir = data / "scale-frontier"
            save_dir.mkdir(parents=True)
            sentinel = save_dir / "rehearsal-save.dat"
            original = b"synthetic campaign bytes; never modify these\n"
            sentinel.write_bytes(original)
            fixture.mkdir()
            (fixture / "sitecustomize.py").write_text(FIXTURE)
            cfg = {
                "latest": LATEST, "catalog": CATALOG,
                "asset_url": f"https://github.com/Reblebro/-Scale/releases/download/{tag}/{asset}",
                "asset_path": str(candidate), "phase": "preview",
                "metadata": {"tag_name": tag, "draft": False, "prerelease": True, "assets": []},
            }
            cfg["metadata"]["assets"].append({"name": asset, "state": "uploaded", "size": candidate.stat().st_size,
                                              "digest": "sha256:" + args.candidate_sha256,
                                              "browser_download_url": cfg["asset_url"]})
            config = fixture / "scenario.json"
            config.write_text(json.dumps(cfg))
            env = os.environ.copy()
            for name in ("SteamAppId", "SteamGameId", "SCALE_UPDATER_LAUNCHER", "SCALE_UPDATE_RESTARTED"):
                env.pop(name, None)
            env.update(
                HOME=str(work / "home"), XDG_DATA_HOME=str(data), XDG_CACHE_HOME=str(work / "cache"),
                XDG_CONFIG_HOME=str(work / "config"), SCALE_REHEARSAL_FIXTURE=str(fixture),
                PYTHONPATH=str(fixture), PYTHONNOUSERSITE="1", PYTHONDONTWRITEBYTECODE="1",
                SDL_AUDIODRIVER="dummy", LIBGL_ALWAYS_SOFTWARE="1", SCALE_DISABLE_UPDATE_CHECKS="1",
            )
            env.setdefault("SDL_VIDEODRIVER", "offscreen")
            state = install / ".scale-updates"
            launcher = str(install / "Play-!Scale.sh")

            def launch(*arguments):
                return subprocess.run([launcher, *arguments], env=env, text=True,
                                      stdout=subprocess.PIPE, stderr=subprocess.STDOUT, timeout=100,
                                      check=True).stdout

            before = "!Scale " + old_id["version"][1:]
            if args.baseline_channel == "stable":
                require(before in launch("--force-update", "--version"), "Installed game not the clean baseline")
                await_state(state / "status.txt", "no-compatible-asset", "stable prerelease rejection")
                require(not (fixture / "asset-reads.txt").exists() and not (state / "pending.txt").exists(),
                        "Stable installation attempted a prerelease download")
            else:
                require(before in launch("--skip-update", "--version"), "Installed game not the clean preview baseline")
            cfg["phase"] = "stable"
            cfg["metadata"]["prerelease"] = False
            config.write_text(json.dumps(cfg))
            if args.menu_restart:
                log = fixture / "menu-events.log"
                env.pop("SCALE_DISABLE_UPDATE_CHECKS", None)
                event_source=Path(__file__).with_name("rehearse_linux_picker_quit.c")
                event_shim=fixture / "quit-event.so"
                cc=shutil.which("cc")
                require(cc, "A C compiler is required for the isolated picker rehearsal")
                subprocess.run([cc, "-Wall", "-Wextra", "-shared", "-fPIC", str(event_source),
                                "-o", str(event_shim), "-ldl"], check=True, timeout=30)
                env["LD_PRELOAD"] = str(event_shim)
                env["SCALE_MENU_PROOF_LOG"] = str(log)
                env["SCALE_MENU_PROOF_TAG"] = tag
                # Let the genuine menu checker win instead of the launcher startup
                # check. Keep local promotion, rollback, and startup receipt enabled.
                (state / "last-check.txt").unlink(missing_ok=True)
                bin_dir = fixture / "bin"
                bin_dir.mkdir()
                python_bin = bin_dir / "python3"
                real_python = shutil.which("python3")
                require(real_python, "python3 is required")
                python_bin.write_text(
                    '#!/bin/sh\nif [ "$#" -eq 3 ] && [ "$2" = "--root" ]; then exit 0; fi\n'
                    f'exec {shlex.quote(real_python)} "$@"\n'
                )
                python_bin.chmod(0o700)
                env["PATH"] = str(bin_dir) + os.pathsep + env["PATH"]
                launched = launch("--windowed", "--software")
                require((fixture / "menu-downloaded.txt").read_text().strip()=="menu-check",
                        "The live picker did not fetch the update")
                require(log.read_text().splitlines() == ["baseline-event-loop", "candidate-event-loop"],
                        "Menu did not relaunch exactly once: " + repr(launched))
                await_state(state / "status.txt", "installed " + tag, "confirmed menu relaunch")
                require((state/"current.txt").read_text().strip() == tag, "Wrong menu activation")
                copy = data / "scale-frontier-update-backups" / tag / sentinel.name
                require(sentinel.read_bytes() == copy.read_bytes() == original, "Save was not preserved")
                print(f"PASS: {args.baseline_channel} {old_id['version']} picker relaunches into {tag} once and preserves saves")
                return
            require(before in launch("--force-update", "--version"), "Update replaced the existing game too early")
            await_state(state / "pending.txt", tag, "local update staging")
            await_state(state / "status.txt", "staged " + tag, "verified stage")
            require((fixture / "asset-reads.txt").read_text().splitlines() == ["candidate"],
                    "The small update archive was not read exactly once")
            require(not (state / "current.txt").exists(), "Update activated without relaunch")
            if args.failure_first:
                failure_env = dict(env, SDL_VIDEODRIVER="scale-rehearsal-intentional-video-failure")
                rejected = subprocess.run([launcher, "--software", "--startup-test", "--no-save"],
                                          env=failure_env, text=True, stdout=subprocess.PIPE,
                                          stderr=subprocess.STDOUT, timeout=100)
                require(rejected.returncode != 0, "Startup fault did not fail: " + rejected.stdout)
                await_state(state / "status.txt", "rolled-back " + tag, "failed candidate rollback")
                require(not (state / "current.txt").exists() and
                        (state / "blocked.txt").read_text().strip() == tag,
                        "Failed version was not quarantined")
                require(before in launch("--skip-update", "--version"), "Original build did not relaunch")
                require(sentinel.read_bytes() == original, "Failed launch modified test save")
                print(f"PASS {tag}: failed startup rolled back to {old_id['version']}, quarantined tag, preserved save")
                return
            launched = launch("--software", "--startup-test", "--no-save")
            require("!Scale " + tag[1:] in launched and "rendered initial gameplay" in launched,
                    "Staged executable did not launch and render")
            await_state(state / "status.txt", "installed " + tag, "confirmed launch")
            require((state / "current.txt").read_text().strip() == tag and not (state / "startup-check.txt").exists(),
                    "Activated release pointer or launch receipt did not settle")
            copy = data / "scale-frontier-update-backups" / tag / sentinel.name
            require(sentinel.read_bytes() == copy.read_bytes() == original, "Save bytes changed or were not backed up")
            ratio = 100 * candidate.stat().st_size / baseline.stat().st_size
            print(f"PASS {args.baseline_channel} {old_id['version']} -> {tag}: staged, relaunched and rendered")
            print(f"PASS unchanged save and rollback backup; inherited-world download: {candidate.stat().st_size} bytes ({ratio:.1f}% of bootstrap)")


if __name__ == "__main__":
    main()
