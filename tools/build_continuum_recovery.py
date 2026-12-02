#!/usr/bin/env python3
"""Assemble a small recovery bundle from exact checked-out source."""
import argparse
import hashlib
import json
from pathlib import Path
import re
import subprocess
import zipfile

def build(output: Path, root: Path) -> None:
    source = subprocess.check_output(['git','rev-parse','HEAD'], cwd=root, text=True).strip()
    if not re.fullmatch('[0-9a-f]{40}', source):
        raise ValueError('Invalid source commit')
    payload = (root/'updater/Scale-Updater.ps1').read_bytes()
    if b'# Continuum-Recovery-Protocol: 1' not in payload:
        raise ValueError('Recovery protocol missing')
    output.mkdir(parents=True, exist_ok=True)
    path = output/'Scale-Continuum-Recovery-Windows.zip'
    manifest = {'schema':1,'repository':'Reblebro/-Scale','source':source,
                'sha256':hashlib.sha256(payload).hexdigest()}
    with zipfile.ZipFile(path,'w',compression=zipfile.ZIP_DEFLATED) as z:
        z.writestr('payload/Scale-Updater.ps1',payload)
        z.writestr('recovery.json',json.dumps(manifest,sort_keys=True,indent=2)+'\n')
        z.writestr('Recover-Continuum.ps1',(root/'tools/Recover-Continuum.ps1').read_bytes())
        z.writestr('Recover-Continuum.cmd','@echo off\r\nsetlocal\r\npowershell.exe -NoProfile -ExecutionPolicy Bypass -File "%~dp0Recover-Continuum.ps1"\r\nif errorlevel 1 echo Recovery refused or failed. Existing game retained.\r\npause\r\n')
        z.writestr('READ-ME.txt','Obtain this entire ZIP from the owner-approved exact GitHub Actions build. Extract outside the game. Close !Scale. Run Recover-Continuum.cmd and select the existing v0.8.18/v0.8.20/v0.8.21/v0.8.24 stable game folder when prompted. Original updater is backed up. Next normal launch checks stable updates. Does not install a game release or change channels. Local archive hashes are integrity checks, not an independent signature.\n')
    (output/'SHA256SUMS.txt').write_text(hashlib.sha256(path.read_bytes()).hexdigest()+'  '+path.name+'\n',encoding='ascii')

if __name__=='__main__':
    p=argparse.ArgumentParser()
    p.add_argument('--output',type=Path,required=True)
    a=p.parse_args()
    build(a.output,Path(__file__).resolve().parents[1])
