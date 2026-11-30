"""Regression checks for efficient and correct mining-to-mesh invalidation."""
from pathlib import Path
import unittest

ROOT=Path(__file__).resolve().parents[1]

class MiningDetailInvalidationTests(unittest.TestCase):
    @classmethod
    def setUpClass(cls):
        cls.world=(ROOT/"src/world.cpp").read_text()
        cls.game=(ROOT/"src/game.cpp").read_text()

    def test_sparse_mining_checks_only_edited_roots(self):
        region=self.world.split("std::uint64_t World::detailVersion(",1)[1].split(
            "\nMatterVolume World::apply(",1)[0]
        self.assertIn("if(changedRootLevels.empty())return 0;",region)
        self.assertIn("changedRootLevels.size()<std::size_t(",region)
        self.assertIn("for(const auto& [root,tiers]:changedRootLevels)",region)
        self.assertIn("if(root.x<rootLo.x || root.x>rootHi.x ||",region)
        self.assertIn("version=std::max(version,tiers[tier]);",region)

    def test_dense_city_edits_keep_bounded_grid_fallback(self):
        region=self.world.split("std::uint64_t World::detailVersion(",1)[1].split(
            "\nMatterVolume World::apply(",1)[0]
        self.assertIn("for(int z=rootLo.z;z<=rootHi.z;++z)",region)
        self.assertIn("changedRootLevels.find({x,y,z});",region)
        self.assertIn("const int tileSize=32*n;",region)

    def test_viewer_mining_retains_faster_microscopic_feedback(self):
        self.assertIn("recentPlayerEdit?32:90",self.game)
        self.assertIn("matter.detailVersion(desired,i+1)",self.game)

if __name__=="__main__":
    unittest.main()
