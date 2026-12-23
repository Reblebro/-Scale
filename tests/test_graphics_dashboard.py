"""All visible options must work without a graphics menu scroll or fake toggles."""
from pathlib import Path
import unittest
R=Path(__file__).resolve().parents[1]

class GraphicsDashboardContracts(unittest.TestCase):
    def test_shared_grid_navigation_and_clicks(self):
        game=(R/'src/game.cpp').read_text()
        layout=(R/'src/graphics-dashboard.hpp').read_text()
        self.assertIn('constexpr int Columns=3, Rows=12, Count=Columns*Rows;',layout)
        self.assertIn('inline constexpr std::array<int,Count> VisualOrder',layout)
        self.assertIn('graphicsui::row(dash,visual)',game)
        self.assertIn('graphicsui::hit(layout,mouseX,mouseY)',game)
        self.assertIn('graphicsui::position(selected)',game)
        self.assertIn('graphicsui::step(graphicsRow,1)',game)
        self.assertIn('graphicsui::column(graphicsRow)',game)
        self.assertNotIn('std::clamp(graphicsRow-11',game)
        self.assertNotIn('first+12',game[game.index('void Game::drawSettings('):game.index('void Game::drawSettings(')+5500])

    def test_real_effects_and_legacy_settings(self):
        render=(R/'src/render.cpp').read_text()
        header=(R/'src/render.hpp').read_text()
        self.assertIn('static constexpr int Count=36;',header)
        self.assertIn('out<<"SCALE_GRAPHICS 5',render)
        self.assertIn('version<=4?19:Count',render)
        self.assertNotIn('cameraMotion',render)
        self.assertNotIn('motionMode',render)
        self.assertIn('row==26?upscaler:',render)
        self.assertIn('i==26?0:value(i)',render)
        self.assertIn('SCALE_TEMPORAL 1',render)
        for prop in ('sharpen','grain','vignette','motionBlur','depthOfField',
                     'deband','saturation','contrast','gamma','temperature',
                     'aoPower','aoRadius','bloomPower','bloomRadius','toneCurve'):
            self.assertIn('&GraphicsOptions::'+prop,render)
        self.assertIn('case 26:return std::array<const char*,5>',render)
        self.assertIn('if(row==26){motionBlur=0;upscaler=',render)
        self.assertIn('if(dofMode>0)',render)
        self.assertIn('if(sharpenMode>0)',render)
        self.assertIn('needsPost(graphics_)',render)
        self.assertIn('extraPost(g)',render)
        self.assertIn('(g.bloom && g.bloomPower)',render)
        self.assertIn('(g.occlusion && g.aoPower)',render)
        self.assertIn('view.fov*=std::array<float,5>',(R/'src/game.cpp').read_text())

    def test_no_cinematic_effects_forced(self):
        render=(R/'src/render.cpp').read_text()
        self.assertIn('Motion blur is permanently removed',render)
        self.assertIn('const int quality=renderer.graphics().weaponFX;', (R/'src/game-expedition.cpp').read_text())

if __name__=='__main__':
    unittest.main()
