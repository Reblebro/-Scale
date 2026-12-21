"""Normal gameplay double-click delegates to the stable auto-update launchers.

Diagnostic CLIs must remain direct and should never initiate an update check.
"""
from pathlib import Path
import os
import re
import shutil
import subprocess
import tempfile
import unittest

ROOT=Path(__file__).resolve().parents[1]

class DefaultUpdaterTests(unittest.TestCase):
    def test_default_dispatch_exists_on_windows_and_linux(self):
        src=(ROOT/'src/main.cpp').read_text()
        self.assertIn('delegateDefaultLaunchToUpdater(argc)',src)
        self.assertIn('argc!=1',src)
        self.assertIn('"SCALE_UPDATER_LAUNCHER"',src)
        self.assertIn('"SCALE_DISABLE_UPDATE_CHECKS"',src)
        self.assertIn('steamDepotManaged(root)', src)
        self.assertNotIn('std::getenv("SteamAppId")', src)
        self.assertIn('CreateProcessW(nullptr,command.data()',src)
        self.assertIn('execl("/bin/sh","sh",path.c_str()',src)
        self.assertIn('if(!std::filesystem::is_regular_file(script))return -1;',src)
        self.assertIn('SCALE_UPDATER_LAUNCHER=1 SCALE_UPDATE_RESTARTED="$RESTARTED" "$GAME" "$@"', (ROOT/'Play-!Scale.sh').read_text())
        ps=(ROOT/'updater/Scale-Updater.ps1').read_text()
        self.assertIn("$env:SCALE_UPDATER_LAUNCHER='1'",ps)
        self.assertIn('https://api.github.com/repos/Reblebro/-Scale/releases/latest',ps)

    @unittest.skipUnless(os.name=='posix' and (ROOT/'scale-frontier').exists(), 'Linux game binary unavailable')
    def test_direct_executable_uses_launcher_without_recursion(self):
        with tempfile.TemporaryDirectory(prefix='scale-auto-default-') as tmp:
            root=Path(tmp)
            game=root/'scale-frontier';shutil.copy2(ROOT/'scale-frontier',game)
            launcher=root/'Play-!Scale.sh'
            launcher.write_text('#!/bin/sh\n[ "$SCALE_UPDATER_LAUNCHER" = "" ] || exit 88\nexit 47\n')
            launcher.chmod(0o755)
            env=os.environ.copy()
            for key in ('SCALE_UPDATER_LAUNCHER','SCALE_DISABLE_UPDATE_CHECKS','SteamAppId','SteamGameId'):
                env.pop(key,None)
            launched=subprocess.run([str(game)],env=env,capture_output=True,text=True,timeout=10)
            self.assertEqual(launched.returncode,47,launched.stderr)
            version=subprocess.run([str(game),'--version'],env=env,capture_output=True,text=True,timeout=5)
            self.assertEqual(version.returncode,0,version.stderr)
            source=(ROOT/'src/scale-version.hpp').read_text()
            expected=re.search(r'Current\s*=\s*"(\d+\.\d+\.\d+)"',source).group(1)
            self.assertEqual(version.stdout.strip(),'!Scale '+expected)

if __name__=='__main__':unittest.main()
