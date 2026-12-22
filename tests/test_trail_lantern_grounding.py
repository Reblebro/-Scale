"""Regression contracts for persistent procedural path lanterns.

Actual excavation and collision behavior is exercised separately by the
native tests/trail-ground-anchor-smoke.cpp. These checks guard integration.
"""
from pathlib import Path
import unittest

ROOT=Path(__file__).resolve().parents[1]

class TrailLanternGroundingTests(unittest.TestCase):
    @classmethod
    def setUpClass(cls):
        cls.trail=(ROOT/"src/trail-world.hpp").read_text()
        cls.art=(ROOT/"src/lantern-art.hpp").read_text()
        cls.game=(ROOT/"src/game.cpp").read_text()
        cls.world=(ROOT/"src/world.cpp").read_text()

    def test_mining_does_not_delete_seeded_lantern(self):
        self.assertNotIn('if(world.altered(base) || !world.sample(0,base).solid())continue;',self.trail)
        self.assertIn('if(!world.altered(base) && !world.sample(0,base).solid())continue;',self.trail)
        self.assertIn('p.y=roof->height(p.x-column.x,p.z-column.z);',self.trail)

    def test_support_reaches_next_existing_ground(self):
        self.assertIn('inline double trailFoundationBottom(const World& world,Vec foot)',self.trail)
        self.assertIn('world.sample(0,{x,y,z}).solid()',self.trail)
        self.assertIn('return std::min(foot.y,double(y+1));',self.trail)
        self.assertIn('inline void groundedFooting(Geometry& frame,Vec foot,double stableY)',self.art)
        self.assertIn('lanternart::groundedFooting(posts,p,foundationBottom);',self.game)

    def test_post_and_light_share_the_original_seeded_anchor(self):
        self.assertIn('for(Vec p:cachedTrail(chunk))',self.game)
        self.assertIn('const double footing=natural::trailFoundationBottom(world,p);',self.game)
        self.assertIn('trailFixture(trailPosts,trailSuspended,trailFlames,trailGlass,p-origin.v(),footing-origin.y);',self.game)
        self.assertIn('mesh.postContacts.push_back({{p.x,footing<p.y-.075?footing:p.y,p.z},.53f});',self.game)
        self.assertIn('lanternart::post(posts,flames,p,2.20,trailHand(p),&glass,&hanging);',self.game)
        self.assertIn('p=lanternart::trailLightSource(p,2.20,trailHand(p));',self.game)
        self.assertIn('return hangingCenter(foot,height,orientation)+Vec{0,WickLightHeight*TrailCageSize,0};',self.art)
        self.assertIn('renderer.translucent(true);',self.game)
        self.assertIn('renderer.translucent(false);',self.game)

    def test_edit_invalidates_chunk_not_every_frame(self):
        self.assertIn('changedTiles[{tile.x,0,tile.z}]=revision_;',self.world)
        self.assertIn('mesh.version=world.meshVersion(chunk);',self.game)
        self.assertIn('if(auto found=trailCache.find(tile);',self.game)
        self.assertIn('found->second.revision==revision',self.game)

if __name__=="__main__":
    unittest.main()
