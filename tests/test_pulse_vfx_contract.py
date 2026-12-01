"""Ensure pulserifle visuals never invent collisions or override ammunition/refunds."""
from pathlib import Path
import unittest
ROOT=Path(__file__).resolve().parents[1]

class PulseFxContracts(unittest.TestCase):
    def test_ballistic_hit_classification_and_timing(self):
        game=(ROOT/'src/game-expedition.cpp').read_text()
        self.assertIn('const auto terrain=witnessRay(eye,ray,reach);',game)
        self.assertIn('const double intercept=witnessHit(eye,ray,obstacle);',game)
        self.assertIn('pulsefx::Impact::Terrain',game)
        self.assertIn('pulsefx::Impact::Creature',game)
        self.assertIn('pulsefx::Impact::Witness',game)
        self.assertIn('if(stop>=reach-1e-5)surface=pulsefx::Impact::None;',game)
        self.assertIn('++shotSequence',game)
        self.assertIn('bag[PulseRounds]-=FullBlock;',game)
        self.assertIn('dread::reward(bag,lootState)',game)

    def test_static_meshing_and_bounded_draw_calls(self):
        game=(ROOT/'src/game-expedition.cpp').read_text()
        assert 'pulsefx::build(wake,core,shock,sparks,ember,scorch,muzzle)' in game
        self.assertIn('pulseWake.upload(wake);',game)
        self.assertIn('pulsefx::trailSamples(quality,renderer.graphics().bloom)',game)
        self.assertIn('pulsefx::impactVisible(bolt.impact,bolt.age)',game)
        self.assertIn('if(added>=2',game)
        self.assertIn('bolt.family!=family || bolt.level!=level',game)

    def test_lights_reuse_existing_fixed_budget_and_support_tints(self):
        renderer=(ROOT/'src/render.cpp').read_text()
        self.assertIn('uniform vec3 lampTint[8];',renderer)
        self.assertIn('glUniform3fv(uni(shader,"lampTint"),count,lightTints);',renderer)
        self.assertIn('F lightTints[24]{};',renderer)
        self.assertIn('lamp.trail?Color{1.f,.68f,.34f}:lamp.tint',renderer)

if __name__=="__main__":unittest.main()
