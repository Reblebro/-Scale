"""Xbox layout regression tests. Game logic is also checked by native game self-tests."""
from pathlib import Path
import re, unittest
R=Path(__file__).resolve().parents[1]
class XboxTests(unittest.TestCase):
    def test_sdl2_button_indexes(self):
        s=(R/'src/controller.hpp').read_text()
        for name,idx in {'Jump':0,'Back':1,'Context':2,'Weapon':3,'View':4,'Start':6,
                         'Sprint':7,'Crouch':8,'Grow':9,'Shrink':10,'DUp':11,'DDown':12,
                         'DLeft':13,'DRight':14,'Aim':15,'Fire':16,'Touchpad':17}.items():
            self.assertRegex(s,rf'\b{name}={idx}\b')
    def test_gameplay_menu_separation(self):
        s=(R/'src/main.cpp').read_text()
        for fragment in ('Pad::Context))game->controllerContextAction()',
                         'Pad::Weapon))game->key(platform::X)',
                         'Pad::Back))game->controllerInteractOrAscend()',
                         'controller.pressed(Pad::Jump)||controller.touchpadClicked()',
                         'case Confirm:menuKey(platform::Enter);',
                         'controller.gameplayHeld(Pad::Jump)',
                         'padAimEdge=controller.pressed(Pad::Aim)',
                         'padFireEdge=controller.pressed(Pad::Fire)',
                         'if(padAimEdge)game->button(3)',
                         'if(padFireEdge)game->button(1)',
                         'game->key(platform::P)',
                         'game->key(platform::F)',
                         'game->key(platform::M)'):
            self.assertIn(fragment,s)
        self.assertLess(s.index('game->applyGyroAim(d.yaw,d.pitch)'),s.index('if(padFireEdge)game->button(1)'))
        self.assertLess(s.index('game->look(x*dt*740,y*dt*650,true)'),s.index('if(padFireEdge)game->button(1)'))
    def test_reloading_and_crafting(self):
        s=(R/'src/game.cpp').read_text()
        e=(R/'src/game-expedition.cpp').read_text()
        for x in ('void Game::reloadRifle()','rifleReloadRemaining=0.85;',
                  'void Game::controllerContextAction()',
                  'if(armed && weapon==PulseRifle){reloadRifle();return;}',
                  'out<<"rifleloaded "<<rifleLoaded',
                  'key=="rifleloaded"','check(crafting,"controller X opens camp crafting',
                  'if(key==R && armed && weapon==PulseRifle){reloadRifle();return;}'):
            self.assertIn(x,s)
        self.assertIn('if(rifleLoaded<=0)',e)
        self.assertIn('--rifleLoaded;',e)
if __name__=='__main__':unittest.main()
