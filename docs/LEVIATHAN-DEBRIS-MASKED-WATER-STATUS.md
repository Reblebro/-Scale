# W03 masked partial-wet debris status

## Current integration point

Branch: `leviathan/w03-cut-face-debris-loads`

The branch is now a merge commit over the latest verified NEXUS integration head `6bb2d920a074d3e1f16125c71a961d61950dbb1f`, while retaining the W03 implementation history as its second parent. The shared parent remains PR #213's `physics/nexus-native-human-fish-convergence` lane.

## Verified results

The optimized and sanitizer workflow passed on the W03 implementation immediately before the NEXUS base merge:

- Detached cubic debris regression: pass.
- Partial-wet cube geometry: 652 analytic cases and 8,704 seeded cuts, maximum normalized error (5.33e-15).
- Terrain-masked partial-wet debris stage: pass.
- Wet volume: 0.842306204336 m³.
- Projected area: 1.01710678119 m².
- Passive kinetic change: -0.00343806423364 J.
- Energy accounting residual: -4.34e-19 J.
- AddressSanitizer, UndefinedBehaviorSanitizer, and float-cast-overflow sanitizer: pass.

Fresh merged-head workflow run 49578127615 passed on commit `e8c9a496806db6f87ae6f52243be91dd40f20279`, including optimized and sanitizer phases. The subsequent status-document update changes documentation only.

## Integration status

This remains a force-stage adapter, not production activation. It uses the canonical conservative full-cell mask and uniform face mass. The outer owner must still stage all actors, advance the canonical domain once, and publish only after field acceptance. Partial-cell face mass and pressure/transport integration remain separate gates.
