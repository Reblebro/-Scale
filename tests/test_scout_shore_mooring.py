"""The swim step that leaves the shoreline must not create a scout."""
from pathlib import Path
import shutil
import subprocess
import tempfile
import unittest

ROOT = Path(__file__).resolve().parents[1]
HARNESS = r"""
#include "campaign-swim.hpp"
#include "campaign-sub.hpp"
#include <cassert>
#include <string_view>
int main(){
    const auto wet=[](Vec p){return p.x<0.&&p.y<4.;};
    const auto sweep=[](Vec,double,int,double d){return d;};
    const auto scoutClear=[](Box b){return b.hi.x<=0.;};
    const auto scoutPath=[](Vec,Vec){return true;}; // open air above this bank
    struct World { decltype(wet)& waterAt; } world{wet};
    campaign_swim::State swimming;
    campaign_sub::State scoutSub;
    Vec feet{-.01,2.,0};
    const double yaw=-Pi/2; // point back toward open water
    const bool modernWorld=true;
    const double zoom=0.;
    int hints=0;
    const auto message=[&](std::string_view){++hints;};
    const auto runMooring=[&](){
MOORING_BLOCK
    };
    swimming.active=true;
    swimming.velocity={2.,0,0};
    assert(campaign_swim::advance(swimming,feet,1.,1.5,1./30.,{1,0,0},
        0.,false,1.,wet,sweep));
    assert(feet.x>=0.&&!swimming.active);
    runMooring();
    assert(!scoutSub.position&&scoutSub.searchCooldown==0.&&hints==0);

    feet={-.1,2.,0};
    assert(campaign_swim::advance(swimming,feet,1.,1.5,1./30.,{},
        0.,false,1.,wet,sweep));
    assert(swimming.active);
    runMooring();
    assert(scoutSub.position&&scoutSub.searchCooldown>0.&&hints==1);
    runMooring();
    assert(hints==1);
}
"""

class ScoutShoreMooringTests(unittest.TestCase):
    @unittest.skipUnless(shutil.which("c++"), "C++ compiler unavailable")
    def test_leaving_water_does_not_moor_or_consume_retry(self):
        game = (ROOT / "src/game.cpp").read_text()
        # Compile the actual gameplay block, not a copy of its condition.
        end = game.index("\n        }", game.index("A scout sub is moored nearby."))
        start = game.rindex("\n        if(", 0, game.index("scoutSub.searchCooldown=1.5;", game.index("if(!flying && campaign_swim::advance")))
        source = HARNESS.replace("MOORING_BLOCK", game[start:end + len("\n        }")])
        with tempfile.TemporaryDirectory() as temp:
            exe = Path(temp) / "shore-moor"
            build = subprocess.run(
                ["c++", "-std=c++20", "-Wall", "-Wextra", "-Werror",
                 "-I", str(ROOT / "src"), "-x", "c++", "-", "-o", str(exe)],
                input=source, text=True, capture_output=True, timeout=60,
            )
            self.assertEqual(build.returncode, 0, build.stderr)
            run = subprocess.run([str(exe)], cwd=temp, capture_output=True, text=True, timeout=10)
            self.assertEqual(run.returncode, 0, run.stderr)
