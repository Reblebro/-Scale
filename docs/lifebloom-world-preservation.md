# Lifebloom world preservation contract

Coordination: issues #33 and #39. Nexus adopts W2's native-tested implementation rather than combining competing indexes. W1 owns Game replay and caller persistence; W2 World/index/performance; W3 construction; W4 settlement generation; W8 independent witnesses; W6 player identity.

- Ordered player-authored edit records, including explicit Air, architectural flags and terrain surfaces, are authoritative. No new ownership file or save format.
- World::restoreEdit records saved intent even if material already matches. Normal no-ops do not invent ownership.
- World::apply(edit,false) cannot overwrite owned cells. Partial coarse writes split into unowned siblings; partial sloped surface writes skip conservatively.
- World::playerOwned tests full ownership; World::altered includes procedural geometry. Reset clears geometry and intent indexes. Ordered save compaction retains later child overrides.
- W4/W8 independent witnesses retain their original assertions; only the replay entry point changes. Strict candidate success required. W3 micro witness and actual Game campaign-parser witness are distinct.
- Shared wardrobe sync failure does not invalidate a committed campaign. Preserve unreadable/newer profile and world-local unlocks; warn without blocking exit. Invalid or duplicate campaign wardrobe records preserve the original save.
- All eleven release gates remain mandatory. Acceptance workflow cannot publish.
