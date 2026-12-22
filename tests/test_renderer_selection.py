"""Renderer registration, fallback honesty, menu bindings and updater boundary."""
from pathlib import Path
import os
import shutil
import subprocess
import tempfile
import unittest

ROOT = Path(__file__).resolve().parents[1]

class BackendSelectionTests(unittest.TestCase):
    def test_backend_selection_retains_requested_api_and_reports_active_api(self):
        source = (ROOT/'src/main.cpp').read_text()
        self.assertIn('"vulkan" || name=="zink"', source)
        self.assertIn('"d3d11" || name=="dx11"', source)
        self.assertIn('"d3d12" || name=="dx12"', source)
        self.assertIn('renderer.activeBackend(live?3:(zinkActive?1:0))', source)
        self.assertIn('surface->submit(*packet,std::cout)', source)
        self.assertLess(source.index('surface->submit(*packet,std::cout)'), source.index('const auto openWorld='))
        self.assertIn('No player save opened; falling back to OpenGL 3.3.', source)
        self.assertIn('renderer.graphics().backend=explicitBackend?', source)
        self.assertIn('using OpenGL 3.3.', source)
        self.assertIn('if(!isZinkContext())throw', source)
        self.assertIn('Falling back to native OpenGL', source)

    def test_render_setting_is_backward_compatible(self):
        source = (ROOT/'src/render.cpp').read_text()
        self.assertIn('"SCALE_GRAPHICS 5', source)
        self.assertIn('version<=4?19:Count', source)
        self.assertIn('version<1 || version>5', source)
        self.assertIn('const int savedBackend=backend', source)
        self.assertIn('"DX11 preview"', source)
        self.assertIn('"DX12 experimental"', source)

    def test_menu_handlers_cover_core_mouse_actions(self):
        game=(ROOT/'src/game.cpp').read_text()
        self.assertIn('menuui::hitPause',game)
        self.assertIn('menuui::hitSettingsHome',game)
        self.assertIn('void Game::menuScroll(int steps)',game)
        self.assertIn('toggleFullscreenFromMenu=true',game)
        main=(ROOT/'src/main.cpp').read_text()
        self.assertIn('consumeFullscreenMenuToggle()',main)
        self.assertIn('menu_frame_input::wheelSteps(menuWheelCarry,amount)',main)
        self.assertIn('if(steps)game->menuScroll(steps);',main)
        self.assertIn('game && game->navigating() &&',main)
        self.assertIn('!game->commandWheelOpen() && !game->inspectingObject()',main)
        self.assertIn('game->menuHover(',main)
        self.assertIn('window.drawable(&w,&h)',main)
        self.assertIn('SDL_GL_GetDrawableSize(handle,w,h)',main)

    def test_native_d3d_probe_is_dynamically_loaded_not_fake_rendering(self):
        src=(ROOT/'src/native-backend-probe.hpp').read_text()
        self.assertIn('LoadLibraryW(L"d3d11.dll")',src)
        self.assertIn('LoadLibraryW(L"d3d12.dll")',src)
        self.assertIn('D3D11CreateDevice',src)
        self.assertIn('D3D12CreateDevice',src)
        self.assertIn('scene renderer still unported',src)

    def test_windows_packager_version_gate(self):
        script=(ROOT/'Build-Windows.ps1').read_text()
        # Use the canonical compiled version, not a fixed historical version.
        import re
        version_file=(ROOT/'src/scale-version.hpp').read_text()
        version=re.search(r'Current\s*=\s*"([0-9]+\.[0-9]+\.[0-9]+)"',version_file)
        self.assertIsNotNone(version)
        self.assertIn("Join-Path $PSScriptRoot 'src/scale-version.hpp'",script)
        self.assertIn("$versionHeader -cnotmatch",script)
        self.assertIn("$Release = 'v' + $Matches[1]",script)
        self.assertIn("$LASTEXITCODE -ne 0 -or $identity -cne ('!Scale '+$Release.Substring(1))",script)
        self.assertIn("--platform windows --version $Release",script)
        self.assertTrue((ROOT/'Recover-!Scale.cmd').is_file())
        self.assertIn('-Rollback',(ROOT/'Recover-!Scale.cmd').read_text())

    def test_linux_skip_update_disables_in_game_network_checks(self):
        with tempfile.TemporaryDirectory(prefix='scale-skip-') as tmp:
            root = Path(tmp)
            launch = root / 'Play-!Scale.sh'
            shutil.copy2(ROOT / launch.name, launch)
            launch.chmod(0o755)
            game = root / 'scale-frontier'
            game.write_text('#!/bin/sh\nif [ "$SCALE_DISABLE_UPDATE_CHECKS" = "1" ]; then exit 0; else exit 33; fi\n')
            game.chmod(0o755)
            run = subprocess.run([str(launch), '--skip-update'], cwd=root, capture_output=True, text=True, timeout=10)
            self.assertEqual(run.returncode, 0, run.stderr)
            self.assertFalse((root/'.scale-updates/current.txt').exists())

    def test_windows_launcher_scopes_and_restores_skip_flag(self):
        source = (ROOT / 'updater/Scale-Updater.ps1').read_text()
        self.assertIn('if ($SkipUpdate) { $env:SCALE_DISABLE_UPDATE_CHECKS=', source)
        self.assertIn('priorDisabledMarker', source)
        self.assertIn('Remove-Item Env:SCALE_DISABLE_UPDATE_CHECKS', source)

    @unittest.skipUnless((ROOT/'scale-frontier').exists(), 'binary unavailable')
    def test_renderer_cli_diagnostics(self):
        bin = ROOT/'scale-frontier'
        listed = subprocess.run([str(bin), '--list-renderers'],capture_output=True,text=True,timeout=5)
        self.assertEqual(listed.returncode, 0, listed.stderr)
        self.assertIn('OpenGL 3.3: ready',listed.stdout)
        self.assertIn('D3D11: native Windows geometry preview available',listed.stdout)
        self.assertIn('D3D12: experimental native Windows gameplay after actual startup probe',listed.stdout)
        self.assertIn('OpenGL fallback if unavailable',listed.stdout)
        self.assertIn('full game still uses OpenGL',listed.stdout)
        self.assertIn('Direct3D 11/12: Windows-only',listed.stdout)
        version = subprocess.run([str(bin), '--version'],capture_output=True,text=True,timeout=5)
        import re
        expected=re.search(r'Current\s*=\s*"([0-9]+\.[0-9]+\.[0-9]+)"', (ROOT/'src/scale-version.hpp').read_text())
        self.assertIsNotNone(expected)
        self.assertIn('!Scale '+expected.group(1),version.stdout)

if __name__ == '__main__':unittest.main()
