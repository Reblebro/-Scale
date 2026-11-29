#!/usr/bin/env python3
"""Extract the audited v0.7.20 cumulative source payload for CI builds.

This is a build helper only. It does not patch player installations.
"""
from __future__ import annotations
import ast
import base64
import hashlib
import io
import json
from pathlib import Path
import zipfile

ROOT = Path(__file__).resolve().parents[1]
PATCHER = ROOT / "release-candidates/v0.7.20/Scale-v0.7.20-Cumulative-Source-Patcher.py"

def main() -> None:
    module = ast.parse(PATCHER.read_text(encoding="utf-8"))
    literal = next(
        ast.literal_eval(node.value)
        for node in module.body
        if isinstance(node, ast.Assign)
        and any(isinstance(t, ast.Name) and t.id == "_ARCHIVE" for t in node.targets)
    )
    with zipfile.ZipFile(io.BytesIO(base64.b85decode(literal))) as z:
        manifest = json.loads(z.read("manifest.json"))
        if manifest.get("release") != "v0.7.20":
            raise SystemExit("Incorrect cumulative payload version")
        files = manifest["files"]
        actual = {name.removeprefix("payload/") for name in z.namelist() if name.startswith("payload/")}
        if set(files) != actual:
            raise SystemExit("Unexpected or missing cumulative file")
        for rel in sorted(files):
            relpath = Path(rel)
            if relpath.is_absolute() or ".." in relpath.parts or "\\" in rel:
                raise SystemExit(f"Unsafe path: {rel}")
            data = z.read("payload/" + rel)
            dest = ROOT / rel
            if dest.is_symlink():
                raise SystemExit(f"Refusing symlink: {rel}")
            dest.parent.mkdir(parents=True, exist_ok=True)
            dest.write_bytes(data)
            if rel.endswith(".sh"):
                dest.chmod(dest.stat().st_mode | 0o111)
            print("source:", rel, hashlib.sha256(data).hexdigest()[:12])
    version_text = (ROOT / "src/scale-version.hpp").read_text(encoding="utf-8")
    if "0.7.20" not in version_text:
        raise SystemExit("Game version header does not identify v0.7.20")

if __name__ == "__main__":
    main()
