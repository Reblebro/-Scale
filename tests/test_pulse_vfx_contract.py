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
        self.assertIn('pulsefx::flightTime(stop,size)',game)
        self.assertIn('pulsefx::classifySurface(terrain->id)',game)
        self.assertIn('bag[PulseRounds]-=FullBlock;',game)
        self.assertIn('dread::reward(bag,lootState)',game)

    def test_static_meshing_and_bounded_draw_calls(self):
        game=(ROOT/'src/game-expedition.cpp').read_text()
        assert 'pulsefx::build(wake,core,shock,sparks,ember,scorch,muzzle)' in game
        self.assertIn('pulseWake.upload(wake);',game)
        self.assertIn('pulsefx::trailSamples(quality,2)',game)
        self.assertIn('pulsefx::impactVisible(bolt.impact,bolt.age,bolt.flight)',game)
        self.assertIn('if(added>=2',game)
        self.assertIn('pulsefx::fragmentOffset(normal,bolt.seed,i,life,bolt.scale,bolt.impact,bolt.surface)',game)
        self.assertIn('pulsefx::visualPitch(direction)',game)
        self.assertIn('pulsefx::visualPitch(normal)',game)
        self.assertIn('pulsefx::fragmentCount(quality,2)',game)
        self.assertNotIn('renderer.draw(pulseSparks,start',game)
        self.assertIn('bolt.family!=family || bolt.level!=level',game)

    def test_lights_reuse_existing_fixed_budget_and_support_tints(self):
        renderer=(ROOT/'src/render.cpp').read_text()
        self.assertIn('uniform vec3 lampTint[8];',renderer)
        self.assertIn('glUniform3fv(uni(shader,"lampTint"),count,lightTints);',renderer)
        self.assertIn('F lightTints[24]{};',renderer)
        self.assertIn('lamp.trail?Color{1.f,.68f,.34f}:lamp.tint',renderer)

    def test_material_response_never_alters_world_or_weapon_state(self):
        fx=(ROOT/'src/pulse-vfx.hpp').read_text()
        self.assertIn('case Grass:case Dirt:case Sand:case Clay:',fx)
        self.assertIn('Vec{0,-type.gravity*age*age,0}',fx)
        self.assertIn('classifySurface(int material)',fx)
        game=(ROOT/'src/game-expedition.cpp').read_text()
        self.assertIn('pulseSoil.upload(soil);',game)
        self.assertIn('pulseMetal.upload(metal);',game)
        self.assertIn('pulseFlesh.upload(flesh);',game)
        self.assertIn('bolt.age>=bolt.flight+pulsefx::MarkLife',game)
        self.assertIn('if(quality>=2 && bolt.impact==pulsefx::Impact::Terrain',game)

if __name__=="__main__":unittest.main()
