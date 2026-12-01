"""Menu update is a controlled one-time relaunch, never live executable replacement."""
from pathlib import Path
import unittest
ROOT=Path(__file__).resolve().parents[1]

class MenuRestartContracts(unittest.TestCase):
    def test_only_world_free_menu_can_restart(self):
        code=(ROOT/'src/main.cpp').read_text()
        self.assertIn('constexpr int UpdateMenuRestart=42;',code)
        self.assertIn('if(picker && stagedUpdateAtMenu(base))',code)
        self.assertIn('exitCode=UpdateMenuRestart;',code)
        self.assertIn('std::getenv("SCALE_UPDATER_LAUNCHER")',code)
        self.assertIn('std::getenv("SCALE_UPDATE_RESTARTED")',code)
        self.assertLess(code.index('game.reset();\n                lock.reset();'),
                        code.index('picker=std::make_unique<WorldPicker>(renderer,save,activeSave);'))

    def test_staying_on_menu_keeps_checking_in_background(self):
        code=(ROOT/'src/main.cpp').read_text()
        self.assertIn('constexpr auto MenuUpdateRefresh=std::chrono::seconds(90);',code)
        self.assertIn('auto nextMenuUpdateCheck=last+MenuUpdateRefresh;',code)
        self.assertIn('if(now>=nextMenuUpdateCheck){',code)
        self.assertIn('nextMenuUpdateCheck=now+MenuUpdateRefresh;',code)
        self.assertIn('checkStableReleasesAtMenu(base);',code)
        self.assertLess(code.index('picker->update(dt);'),code.index('if(now>=nextMenuUpdateCheck){'))
        menu_logic=code[code.index('if(now>=nextMenuUpdateCheck){'):code.index('// Returning from a world has destroyed Game')]
        self.assertNotIn('--activate-pending',menu_logic)
        self.assertNotIn('Promote-Pending',menu_logic)

    def test_windows_relaunch_keeps_session_mutex(self):
        code=(ROOT/'updater/Scale-Updater.ps1').read_text()
        self.assertIn('for ($launchAttempt=0; $launchAttempt -lt 2; $launchAttempt++)',code)
        self.assertIn("$env:SCALE_UPDATE_RESTARTED='1'",code)
        self.assertIn('$result -eq 42',code)
        self.assertLess(code.index('WaitOne(0)'),code.index('for ($launchAttempt=0;'))
        self.assertLess(code.index('for ($launchAttempt=0;'),code.index('if ($sessionOwned) { $session.ReleaseMutex() }'))

    def test_linux_relaunch_keeps_lock(self):
        code=(ROOT/'Play-!Scale.sh').read_text()
        self.assertIn('RESTARTED=0',code)
        self.assertIn('SCALE_UPDATE_RESTARTED="$RESTARTED"',code)
        self.assertIn('RESTARTED=1',code)
        self.assertIn('if [ "$RESULT" -eq 42 ] && [ "$RESTARTED" -eq 0 ]',code)

if __name__=='__main__':
    unittest.main()
