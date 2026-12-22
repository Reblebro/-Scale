"""Shrink-tier shader contracts: user quality stays active at microscopic scales.

These tests validate the failure mode that made normal relief collapse at
high shrink tiers. Source contracts alone do not replace a real GPU preview.
"""
from pathlib import Path
import unittest

ROOT=Path(__file__).resolve().parents[1]

class ShrinkTierShaderTests(unittest.TestCase):
    @classmethod
    def setUpClass(cls):
        cls.render=(ROOT/"src/render.cpp").read_text()
        cls.game=(ROOT/"src/game.cpp").read_text()

    def test_material_normals_are_player_relative_not_absolute_world_size(self):
        shader=self.render
        begin=shader.index("vec3 materialNormal(vec3 p,vec3 normal,float height,float strength){")
        end=shader.index("\nvoid main()",begin)
        block=shader[begin:end]
        self.assertIn("vec3 relative=p*detailInvBody;",block)
        self.assertIn("vec3 dx=dFdx(relative),dy=dFdy(relative);",block)
        self.assertNotIn("vec3 dx=dFdx(p),dy=dFdy(p);",block)

    def test_deep_tier_normal_derivatives_do_not_collapse_to_zero(self):
        # Typical per-pixel player-relative surface step. The historical
        # fixed world-space det of 1e-12 collapses at tier 7 for this pixel step.
        pixel_in_body_units=0.015
        threshold=1e-12
        for tier in range(9):
            body=0.25**tier
            old_det=(body*pixel_in_body_units)**2
            new_det=((body*pixel_in_body_units)/body)**2
            self.assertGreater(new_det,threshold)
            if tier>=7:
                self.assertLess(old_det,threshold)
            else:
                self.assertGreater(old_det,threshold)

    def test_zoom_stable_grain_reused_for_visible_standard_relief(self):
        shader=self.render
        self.assertIn("vec3 microstructure(vec3 pigment,out float microHeight,out float microInfluence)",shader)
        self.assertIn("microHeight=grain;",shader)
        self.assertIn("microInfluence=detailAmount*distanceFade;",shader)
        self.assertIn("if(surfaceQuality>0){",shader)
        self.assertIn("smoothstep(4.,64.,detailInvBody)",shader)
        self.assertIn("relief=mix(relief,microHeight,microBlend);",shader)
        self.assertIn("if(detailInvBody<64.){",shader)

    def test_actual_graphics_quality_passes_to_shader_at_every_scale(self):
        self.assertIn('glUniform1i(uni(shader,"surfaceQuality"),graphics_.detail);',self.render)
        self.assertIn('glUniform1f(uni(shader,"detailInvBody"),1.0/body);',self.render)
        self.assertIn('view.detailBody=scale;',self.game)
        self.assertIn('if(surfaceQuality==3 && layer!=8){',self.render)
        self.assertIn('if(surfaceQuality==3 && !materialGloss',self.render)
        self.assertIn('if(surfaceQuality>0){',self.render)
        # Intentionally no automatic graphics preset or detail downgrade
        # when view precision advances.
        draw=self.game.split("void Game::drawField(){",1)[1].split("\nnamespace {",1)[0]
        self.assertNotIn("renderer.graphics().preset(",draw)
        self.assertNotRegex(draw,r"renderer\.graphics\(\)\.detail\s*=(?!=)")

if __name__=="__main__":
    unittest.main()
