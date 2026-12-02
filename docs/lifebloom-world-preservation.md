# Lifebloom world preservation contract

Nexus claim: issue #39; W2 owns Node/index/performance, W3 construction, W4 procedural generation, W8 independent settlement witness, W6 historical player profile. This branch only owns World intent bookkeeping and Game replay.

- The ordered authored edit log is the canonical persistent intent, including explicit Air, architectural flags, and terrain surfaces.
- World::restore replays saved edits even if the base presently matches their material. Normal gameplay no-ops do not manufacture ownership or inventory.
- World::apply(edit,false) is procedural: it never adds authored ownership and never writes an overlapping authored cell, ancestor or descendant. It may write untouched siblings. Current village and road builders emit finest-tier edits; if a future coarse generator overlaps authored descendants, conservatively skip its entire coarse edit rather than erase intent.
- World::altered is physical geometry, not an ownership test. World::playerEditIntersects is the indexed ownership query. Ancestor and descendant queries use tier coordinates and floor division, including negative positions.
- The save format stays FRONTIER 7, with existing ordered edit/arch records and no new external ownership file. Ownership indices rebuild during load and reset with clearEdits.
- No-op restore records intent without invalidating meshes. Actual edits still go through the existing material/collision/mesh invalidation path. No changes to settlement blueprint, node indexing or generation schedule.
- The native API fixture is not independent settlement acceptance. W8 owns actual regenerated district witness; cumulative native packages and real historical upgrades remain mandatory.
