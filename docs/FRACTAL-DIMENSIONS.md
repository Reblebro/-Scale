# Fractal dimensions — first native review increment

This implementation does not use the old seven portal realms. It keeps the player's original world-space feet, camera coordinates, terrain, time, save slot and normal movement solver. The seed determines a hidden micro-site at admitted coastal boulder and carved waystone props, and at sparse natural-tree root hollows. There is no quest requirement, loading screen, teleport, or macro-terrain substitution.

## Lifetime and ownership

- Macro tiers 0–1: no active site, geometry allocation, or scan; existing macro matter remains authoritative.
- Tier 2 (height 9.375 cm): bounded neighborhood query and warm mesh preparation. The geometry is invisible and has no collision.
- Tier 3 (height 2.34375 cm) or smaller: reveal inside the local activation radius (0.76 m). The world materializes around the player; only parts intersecting their hull are deferred in both drawing and collision, and rejoin automatically once clear. No relocation.
- A resident site stays until the 1.18 m departure radius, local terrain revision invalidation, or grow-out. Growth above the reveal tier immediately removes the overlay from the existing collision solver; ordinary macro collision still determines whether the requested tier fits. The warm mesh is discarded below tier 2.
- One resident site and one two-mesh upload, max 192 parts. No site search, prop collision loop, or additional draw when at macro tier. Actual rendering and collision refer to the same box bounds. The discovery has a ray-tested interaction; it disappears from collision, light and drawing after collection.
- Each initial site has positive and negative swept collision, an open approach, side passages and a physical foundation. Coastal slopes are handled using 45 mm roof-adapted terraces rather than a fictitious level floor. Existing macro solid/water collision remains untouched. Disconnected, obstructed, altered and submerged footprints are rejected rather than tunneling into player builds.

## Discovery persistence

The optional `fractal1` record in FRONTIER 7 stores the typed procedural key and quantized macro anchor for discovered relics, bounded to 4096 entries. Absent record means no discoveries; existing save keys and version remain unchanged. A malformed record follows the existing read-only recovery policy. Macro positions and terrain edits are saved by the original path. The micro-site itself is rebuilt from the same seed and local roof when revisited. No generated geometry is written into the main voxel edit stream. The older reader ignores the unknown optional record; a downgrade can discard the new discovery record on its next save, so do not market the new feature as fully downgrade-persistent.

## Verification

```sh
c++ -std=c++20 -O2 tests/fractal-dimensions-test.cpp -o /tmp/fractal-test
/tmp/fractal-test
sh './Play-!Scale.sh' --skip-update --no-save --verify-fractal /tmp/fractal
```

The native harness searches the actual campaign seed, uses the normal wheel and movement entry points, compares literal world-space coordinates before/after scaling, checks collision and collection, saves/reopens an isolated temporary test slot and writes real macro/micro/explored PPM captures. It is a review tool, not a player-only dependency. No production installer or release feed change.

## Scope

This is the first physical micro-world layer, not an infinite nested world system. It adds three types of seeded local courtyards, miniature landmarks and discovery relics; it does not yet implement editable miniature blocks, autonomous micro-fauna, or a recursive subdimension at each smaller tier. Modern size tiers remain the existing discrete progression; a successful reveal has no loading/teleport, but no frame-rate or zero-hitch guarantee is made without measured native evidence.
