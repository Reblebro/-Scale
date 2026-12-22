# The Keeper's Trail

Leave Cedar Refuge on foot and look for low cedar stakes with brass arrowheads.
They mark an overland route toward Glass Crown. Aim directly at the board and
interact to read it, using your existing keyboard or controller binding. You
do not need to select a quest, open the Atlas, or fit the lens before using it.
The waymarks are scenery and navigation, not checkpoints or fast travel.

The route is generated once from the world seed and the existing two quest
landmarks. It searches a bounded grid, favors moderate climbs, checks between
cells, and will not cut across dry-to-wet transitions, steep rises, or tree
corners. If the two landmarks have no qualifying trail, the game keeps the
existing optional quest and does not fabricate a route. Editorial marker
placement is offset to the side of the trail where ground allows. The markers
never edit terrain and are only visible on loaded ground. Large edits can
hide a post; they do not regenerate the entire path or change the save.

## Proof

- `c++ -std=c++20 -O2 tests/keeper-trail-test.cpp -o /tmp/scale-keeper-test && /tmp/scale-keeper-test`
  verifies obstacle detours, cliffs, trees, invalid coordinates, spacing, and
  identical positions and headings for the same seed.
- `./scale-frontier --software --no-save --verify-world-threads journal.ppm`
  checks a live waymark, captures `journal.ppm.keeper-trail.ppm`, reads the
  board through both input paths, and checks that reading doesn't change
  position, wallet, or quest. It also verifies stable waymarks after reload.
- The trail describes the original terrain, not a live or guaranteed-safe
  path through player excavation, construction, or roaming enemies.
