"""Goblin city textured surfaces must be physical, reusable and gate-safe."""
from pathlib import Path
import unittest

ROOT=Path(__file__).resolve().parents[1]

class CitySurfaceTests(unittest.TestCase):
    @classmethod
    def setUpClass(cls):
        cls.art=(ROOT/'src/game-settlement.cpp').read_text()
        cls.surface=(ROOT/'src/goblin-city-surface.hpp').read_text()
        cls.renderer=(ROOT/'src/render.cpp').read_text()
        cls.textures=(ROOT/'src/render.hpp').read_text()
        cls.voxels=(ROOT/'src/settlement.hpp').read_text()

    def test_dedicated_procedural_materials_not_just_flat_vertex_tints(self):
        self.assertIn('GateRuneTexture,FortressMasonryTexture,FortressWoodTexture,FortressShingleTexture',self.textures)
        self.assertIn('else if(layer>=69 && layer<=71)',self.renderer)
        for marker in ('vec3 limestone=vec3(.82,.81,.78);',
                       'float chip=smoothstep(.73,.90,grit);',
                       'float rings=', 'vec2 tile=uv*vec2(', 'materialNormal(surface,'):
            self.assertIn(marker,self.renderer)
        masonry=self.renderer.split('if(layer==69){',1)[1].split('}else if(layer==70){',1)[0]
        self.assertNotIn('float seam=',masonry)
        self.assertNotIn('vec2 brick=',masonry)
        self.assertNotIn('albedo=mix(albedo,albedo*vec3(.27,.28,.26)',masonry)
        self.assertIn('static_assert(FortressMasonryTexture==69',self.surface)

    def test_no_black_base_grid_and_blended_stone_colours(self):
        self.assertIn('The exposed fortress blocks already receive continuous',self.art)
        self.assertNotIn('Scored limestone courses, alternating quoin blocks',self.art)
        self.assertNotIn('Offset-cut ashlar masonry',self.art)
        self.assertNotIn('BrassTexture,{.23f,.23f,.23f}',self.art)
        self.assertNotIn('inset({x-.17,y+.34,z+.5}',self.art)
        self.assertIn('const float smooth=.40f*sample(x,y,z)',self.surface)
        self.assertIn('const float v=.81f+.09f*smooth;',self.surface)
        self.assertIn('FortressMasonryTexture,limestone);',self.art)

    def test_real_wall_cells_only_never_paint_across_city_gates(self):
        self.assertIn('if(id!=Stone && id!=Clay)continue;',self.surface)
        self.assertIn('settlement::Fortress::material(x,y,z)',self.surface)
        self.assertIn('settlement::Territories::villageMaterial(district,x,y,z)',self.surface)
        self.assertIn('goblincityart::originalMasonry(pristineCity,0);',self.art)
        self.assertIn('goblincityart::originalMasonry(pristineOutpost,variant+1);',self.art)
        self.assertIn('goblincityart::keepTrim(stone);',self.art)
        self.assertIn('goblincityart::physicalMasonry(rebuilt,world,anchor,district);',self.art)
        self.assertNotIn('goblincityart::fortressWalls(stone);',self.art)
        self.assertNotIn('goblincityart::outpostWalls(art,variant+1);',self.art)

    def test_mined_stone_facade_refreshes_only_in_edited_city(self):
        # The underlying block is authoritative, never its old blueprint.
        self.assertIn('world.sample(FineDepth,base+Cell{x,y,z}).id;',self.surface)
        self.assertIn('keepStoneFacades(g,material);',self.surface)
        self.assertIn('bastionFacades(g,material);',self.surface)
        self.assertIn('if(cityMasonryEdits[index]){',self.art)
        self.assertIn('renderer.draw(*masonry,origin,settlement::Fortress::cell);',self.art)
        self.assertIn('renderer.draw(ornament,origin,settlement::Fortress::cell);',self.art)
        self.assertIn('now-cached.lastBuild>=std::chrono::milliseconds(90)',self.art)

    def test_procedural_build_does_not_rebuild_every_other_fortress(self):
        self.assertIn('cityObservedEditCount=edits.size();',self.art)
        self.assertIn('*world.seed!=cityObservedSeed',self.art)
        self.assertIn('if(cityObservedEditCount==edits.size())return;',self.art)
        self.assertIn('const Box changed=Leaf{edit.position,edit.level,edit.id}.bounds();',self.art)
        self.assertIn('if(footprint.intersects(changed))',self.art)
        self.assertIn('sharedCityMasonry[0].upload(pristineCity);',self.art)
        self.assertIn('sharedCityMasonry[variant+1].upload(pristineOutpost);',self.art)

    def test_shingles_timbers_and_physical_windows(self):
        self.assertIn('goblincityart::roofShingles(stone,',self.art)
        self.assertIn('goblincityart::roofShingles(art,',self.art)
        self.assertIn('goblincityart::houseTimbers(stone,house);',self.art)
        self.assertIn('if((rx==0 || rx==h.width-1)',self.voxels)
        self.assertIn('(rz==2 || rz==h.depth-3) && (y==5 || y==6))return Air;',self.voxels)
        self.assertIn('const int count=int(std::ceil((z1-z0)/run));',self.surface)
        self.assertIn('const Color slate{.50f*shade,.55f*shade,.60f*shade};',self.surface)

    def test_static_mesh_build_and_street_level_preview(self):
        start=self.art.index('void Game::makeFortressDetails(){')
        end=self.art.index('void Game::updateMicroDistrict()',start)
        art=self.art[start:end]
        self.assertIn('fortressTrim.upload(stone);',art)
        self.assertIn('hamletTrim[variant].upload(art);',art)
        self.assertNotIn('goblincityart::roofShingles',self.art[end:])
        self.assertIn('renderer.screenshot(path.string()+"-street.ppm")',self.art)

if __name__=='__main__':unittest.main()
