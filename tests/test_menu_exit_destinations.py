"""Navigation labels should never bypass safe save-or-stay logic."""
from pathlib import Path
import unittest
ROOT=Path(__file__).resolve().parents[1]
class MenuExitDestinations(unittest.TestCase):
    def test_pause_has_only_main_menu_exit_for_named_worlds(self):
        game=(ROOT/'src/game.cpp').read_text()
        geometry=(ROOT/'src/menu-hit-test.hpp').read_text()
        self.assertIn('"W       Main Menu"',game)
        self.assertIn('worldTitle.empty()?"Q       Desktop"',game)
        self.assertNotIn('Save and quit',game)
        self.assertNotIn('Save and choose world',game)
        self.assertIn('for(int row=0;row<5;++row)',geometry)
        self.assertIn('case 4:key(worldTitle.empty()?platform::Q:platform::W)',game)
    def test_save_must_succeed_before_main_menu_or_desktop(self):
        game=(ROOT/'src/game.cpp').read_text()
        self.assertIn('if(key==Q || (key==W && !worldTitle.empty())){\n            if(save()){',game)
        self.assertIn('done=key==Q;',game)
        self.assertIn('pickWorld=key==W;',game)
        self.assertIn('Could not save this world. Your session is still open.',game)
    def test_controller_can_select_each_pause_action(self):
        game=(ROOT/'src/game.cpp').read_text()
        header=(ROOT/'src/game.hpp').read_text()
        main=(ROOT/'src/main.cpp').read_text()
        self.assertIn('settingsRow=0,pauseSelection=0;',header)
        self.assertIn('if(key==Up)pauseSelection=std::max(0,pauseSelection-1);',game)
        self.assertIn('if(key==Down)pauseSelection=std::min(4,pauseSelection+1);',game)
        self.assertIn('switch(pauseSelection){',game)
        self.assertIn('case 0:paused=false;break;',game)
        self.assertIn('case 1:this->key(R);break;',game)
        self.assertIn('case 2:this->key(T);break;',game)
        self.assertIn('case 3:toggleFullscreenFromMenu=true;break;',game)
        self.assertIn('case 4:this->key(worldTitle.empty()?Q:W);break;',game)
        self.assertIn('if(game && game->consumeFullscreenMenuToggle())gameInput(platform::F11);',main)
        self.assertIn('const bool selected=i==pauseSelection;',game)
    def test_desktop_home_button_uses_existing_quit_action(self):
        picker=(ROOT/'src/world-picker.cpp').read_text()
        self.assertIn('if(!deleteMode && !editing && desktop.contains(x,y))',picker)
        self.assertIn('key(platform::Escape);return;',picker)
        self.assertIn('s,"DESKTOP",false',picker)
        self.assertIn('Desktop mouse button failed to exit',picker)
if __name__=='__main__':unittest.main()
