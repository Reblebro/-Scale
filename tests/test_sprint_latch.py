"""Sprint is press-to-activate, never press-to-cancel; neutral movement ends it."""
from pathlib import Path
import shutil,subprocess,tempfile,unittest

ROOT=Path(__file__).resolve().parents[1]
SOURCE=r"""
#include "sprint-control.hpp"
#include <cassert>
#include <limits>
int main(){
    input::SprintLatch sprint;
    assert(!sprint.latched());
    assert(sprint.update(true,1.0,true,.016));
    assert(sprint.latched());
    assert(sprint.update(true,1.0,true,.016));
    assert(sprint.update(false,1.0,true,.016));
    // An additional press while moving must NOT disable sprint.
    assert(sprint.update(true,1.0,true,.016));
    assert(sprint.latched());
    assert(sprint.update(false,.05,true,.04)==false);
    assert(sprint.latched()); // stick near neutral, grace period
    assert(sprint.update(false,1.0,true,.016));
    assert(sprint.update(false,0.0,true,.07)==false);
    assert(sprint.latched());
    assert(sprint.update(false,0.0,true,.07)==false);
    assert(!sprint.latched()); // stopped, latch cleared
    assert(!sprint.update(false,1.0,true,.016)); // move alone does not arm
    assert(sprint.update(true,1.0,true,.016)); // deliberate press re-arms
    assert(!sprint.update(false,1.0,false,.016)); // pause/menu cancels
    assert(!sprint.latched());
    assert(!sprint.update(true,1.0,true,.016)); // already-down key cannot rearm after pause
    assert(!sprint.update(false,1.0,true,.016)); // full release first
    assert(sprint.update(true,1.0,true,.016));
    assert(!sprint.update(true,1.0,false,.016)); // focus loss cancels
    assert(!sprint.update(true,1.0,true,.016));
    assert(!sprint.update(false,1.0,true,.016));
    assert(sprint.update(true,1.0,true,.016)); // real new press
    assert(!sprint.update(false,0.0,true,.07));
    assert(!sprint.update(false,0.0,true,std::numeric_limits<double>::quiet_NaN()));
    assert(sprint.latched());
    assert(!sprint.update(false,0.0,true,.07));
    assert(!sprint.latched()); // bad frame never poisons the stop timer
}
"""
class SprintLatchTests(unittest.TestCase):
    def test_gameplay_wiring(self):
        s=(ROOT/"src/main.cpp").read_text()
        g=(ROOT/"src/game.hpp").read_text()
        self.assertIn("input::SprintLatch sprint;",s)
        self.assertIn("controls.brisk=sprint.update(",s)
        self.assertIn("std::hypot(controls.ahead,controls.across)",s)
        self.assertIn("if(!captured)sprint.reset();",s)
        self.assertIn("joystickSensitivity",g)
    @unittest.skipUnless(shutil.which("c++"),"C++ compiler unavailable")
    def test_native_sprint_state_machine(self):
        with tempfile.TemporaryDirectory() as work:
            exe=Path(work)/"sprint-smoke"
            build=subprocess.run(["c++","-std=c++20","-Wall","-Wextra","-Werror",
                                  "-I",str(ROOT/"src"),"-x","c++","-","-o",str(exe)],
                                  input=SOURCE,text=True,capture_output=True,timeout=60)
            self.assertEqual(build.returncode,0,build.stderr)
            result=subprocess.run([str(exe)],capture_output=True,text=True,timeout=10)
            self.assertEqual(result.returncode,0,result.stderr)
if __name__=="__main__": unittest.main()
