"""Keep fast mining and visual feedback independent of terrain construction."""
from pathlib import Path
import unittest

ROOT=Path(__file__).resolve().parents[1]

class MiningSmoothnessTests(unittest.TestCase):
    @classmethod
    def setUpClass(cls):
        cls.shovel=(ROOT/"src/shovel.cpp").read_text()
        cls.game=(ROOT/"src/game.cpp").read_text()
        cls.header=(ROOT/"src/game.hpp").read_text()

    def test_mining_uses_bounded_allocation_free_search_and_exact_fallback(self):
        stroke=self.shovel.split('std::int64_t World::wholeStroke(',1)[1]
        self.assertIn('#include "mining-search.hpp"',self.shovel)
        self.assertIn('miningsearch::nearestInFive(anchor,center)',stroke)
        self.assertIn('if(count==1 && evaluate(nearest)',stroke)
        self.assertIn('miningsearch::StrokeFlags flags;',stroke)
        self.assertIn('flags.eligible(p,anchor,evaluate)',stroke)
        self.assertIn('flags.markSeen(p,anchor)',stroke)
        self.assertIn('std::make_heap(nearby.begin(),nearby.end(),later);',stroke)
        self.assertIn('std::pop_heap(nearby.begin(),nearby.begin()+total,later);',stroke)
        self.assertIn('a.distance==b.distance?a.ordinal>b.ordinal',stroke)
        self.assertIn('if(rejectedNearest && p==*rejectedNearest)continue;',stroke)
        self.assertIn('std::array<Cell,1+6*64> frontier{};',stroke)
        self.assertIn('std::array<Cell,64> cells{};',stroke)
        self.assertNotIn('std::unordered_map<Cell,bool,CellHash>',stroke)
        self.assertNotIn('std::unordered_set<Cell,CellHash>',stroke)
        self.assertNotIn('std::priority_queue<Cell',stroke)

    def test_one_chip_does_not_build_a_64_cell_search_queue(self):
        stroke=self.shovel.split('std::int64_t World::wholeStroke(',1)[1]
        fast=stroke.index('if(count==1 && evaluate(nearest)')
        queue=stroke.index('std::array<Cell,1+6*64> frontier{};')
        self.assertLess(fast,queue)
        self.assertIn('apply({level,nearest,deposit?material:int(Air)});',stroke)
        self.assertIn('apply({level,*start,deposit?material:int(Air)});',stroke)
        self.assertIn('if(cellSize!=count)return 0;',stroke)

    def test_mining_has_shorter_visual_coalescing_than_generation(self):
        self.assertIn('lastPlayerTerrainRevision=world.revision();',self.game)
        self.assertIn('lastPlayerTerrainAt=std::chrono::steady_clock::now();',self.game)
        self.assertIn('if(level<0)notePlayerTerrainEdit(point);',self.game)
        self.assertIn('notePlayerTerrainEdit(camera()+viewDirection(yaw,pitch)*target->distance);',self.game)
        self.assertIn('notePlayerTerrainEdit(lo+Vec{size*.5,size*.5,size*.5});',self.game)
        self.assertIn('desired.contains(floorCell(lastPlayerTerrainPoint*subdivisions(i+1)))',self.game)
        self.assertIn('now-lastPlayerTerrainAt<std::chrono::milliseconds(350)',self.game)
        self.assertIn('const auto interval=std::chrono::milliseconds(recentPlayerEdit?32:90);',self.game)

    def test_voxel_scratch_reused_but_always_cleared_after_mining(self):
        self.assertIn('std::vector<RenderCell> scratch;',self.header)
        self.assertIn('auto& samples=mesh.scratch;',self.game)
        self.assertIn('samples.assign(std::size_t(outer.x)*outer.y*outer.z,RenderCell{});',self.game)
        self.assertNotIn('std::vector<RenderCell> samples(std::size_t(outer.x)*outer.y*outer.z)',self.game)

if __name__=="__main__":
    unittest.main()
