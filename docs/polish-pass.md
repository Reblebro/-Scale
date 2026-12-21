# !Scale gameplay polish: 100 fixed issues

Review branch only. This list counts 100 separately described fixes, not files, assertions, or test cases. It includes player-visible changes and specific runtime correctness issues; supporting test and documentation changes are not counted. All game/save exercises use disposable profiles. Native Linux and targeted synthetic checks are separate from Windows CI and physical controller testing.

## Field Journal, workshop, and camp

1. Map Left no longer jumps forward into the Journal.
2. Visible tabs allow mouse navigation between the Map, Journal and Workshop.
3. The survey panels have a working mouse Close button.
4. Journal stories can be selected by mouse without automatically tracking them.
5. Wheel navigation changes journal focus without selecting a route.
6. Journal rows retain step progress even when marked tracked.
7. Unavailable and completed routes show meaningful status instead of an active-looking tracking action.
8. Workshop rows can be selected by mouse; repeat clicks on a kit do not spend credits.
9. A distinct mouse button installs the selected kit once.
10. Workshop scroll changes the focused kit without buying.
11. Small survey windows use the same fitting geometry for drawing and hit targets.
12. Return to Camp looks for dry, collision-free standing room rather than a fixed position.
13. Camp return clears flight, aiming, posture, and residual motion and leaves the scout in place.
14. Settings rows do not have an invisible right adjustment arrow.

## Survey rules and generated geography

15. Panning no longer jumps when the player crosses the old recenter threshold.
16. Route edges and passive markers apply the same margin bounds.
17. Extreme or invalid yaw does not produce an invalid turn angle.
18. A completed but unpaid story cannot keep a stale pin through reload.
19. The Small Road return really requires normal scale.
20. Current Fins describe horizontal thrust rather than implying a dive boost.
21. Seeded solid trees no longer bury the affected survey targets in the reproduced cases.
22. Shore selection rejects a steep central bump or dip even when opposing edges agree.
23. Wreck placement checks the actual voxel floor corners, not only its center.
24. Previously earned tide-route rewards still pay once if a restored layout has no coast.

## Controller, input routing, and compact menus

25. Opposing D-pad presses no longer masquerade as neutral or leak analog movement.
26. Invalid or held sticks cannot arm menu input on entry.
27. Small stick noise at the movement threshold no longer repeats actions.
28. Near-diagonal stick noise no longer repeatedly flips axis.
29. Menu repeat timing stays consistent at different frame rates.
30. Ambiguous controller inputs wait for release instead of mapping the lowest code.
31. Trigger pressure jitter stops causing repeated digital edges.
32. Touch wheel selection uses the final Lift coordinate, not an earlier position.
33. Malformed touch events cancel rather than strand an open wheel.
34. An existing polled finger is represented when the second finger arrives by event.
35. Late microsecond gyro packets cannot integrate elapsed time twice.
36. Duplicate gyro samples cannot move the legacy timing anchor.
37. A gyro clock reset discards the previous partial batch.
38. Out-of-order legacy samples across timestamp wrap no longer poison timing.
39. Right Ctrl and Shift mappings no longer also trigger the left-side alias.
40. Legacy mapping repair does not steal a still-available Inspect binding.
41. The graphics dashboard fits compact windows.
42. Vertical input stays in its graphics column.
43. Losing touch capability while holding cancels the pending wheel action.
44. Quick swipes with no intermediate Motion packet still resolve.
45. Cancel wins when confirm and cancel arrive in the same menu frame.
46. Jump and touchpad confirmation together issue one confirmation.
47. Start/Options cancels remapping before another simultaneous button can be assigned.
48. Classic settings, crafting, inventory, and pause panels fit a small drawable without shifting their hitboxes.

## World picker and first launch

49. Reusing a free slot focuses the newly created world.
50. Invalid seed text is rejected instead of rewritten into another seed.
51. Controllers can switch between Name and Seed.
52. Clicks outside the field do not steal Name/Seed focus.
53. Fractional and multiple wheel notches retain their intended scroll distance.
54. World-row and action button hit targets match their visible surfaces.
55. Status messages no longer cover the last item or the active dialog.
56. Long picker feedback wraps instead of being cut off at 44 characters.
57. Cancel New World restores the previously selected save.
58. Fractional scroll input does not carry through create/delete dialogs.
59. Seed validation restores focus to the input that needs correction.
60. A duplicate world name returns focus to Name.
61. A begun save is labeled Resume, while a fresh one is labeled Begin.
62. Name and seed can be edited in place with the text cursor and deletion keys.
63. An overlong name entry cannot silently save as a different truncated name.

## Swimming, submarines, and shoals

64. A stall cannot become one large swim displacement.
65. Invalid stored swim velocity can recover on the next valid step.
66. A scout berth at the exact world boundary can be retained in a save.
67. Scout save coordinates do not depend on the caller's decimal formatting.
68. Restoring a scout does not retain the previous helm/cooldown state.
69. A scout that has not passed water validation cannot move or perform an exit.
70. Scout thrust while turning uses the turn interval rather than just the ending heading.
71. Fish check their bodies and turning clearance, not just wet center points.
72. Passive current cannot spill a swimmer from water into air.
73. Leaving suspended water downward clears swim state immediately.
74. Stepping over a low bank does not apply a second swimming axis after landing.
75. Scout docking can find deeper water below a shelf when shallow sites fail.
76. An obstructed hatch can use a checked diagonal exit.
77. Growing does not multiply swimming velocity; shrinking respects body-size limits.
78. Scout placement also looks in previously missed rear-quarter directions.
79. Fish recovery defers a spawn when another fish occupies the candidate.

## Goblins and settlement behavior

80. A very close sight check cannot issue a zero-length ray.
81. Goblins cannot spot nearly straight-up/down targets with a horizontal-only vision cone.
82. Repeatedly crossing the notice boundary cannot repeatedly freeze a sentinel.
83. A collinear ledge pose preserves thigh and shin lengths.
84. Warmed-up goblin posing does not allocate joint vectors each frame.
85. When the Witness is no longer a local threat, guards stand down and trading returns.
86. A nearby player does not keep resetting the guard's obstruction timer.
87. Failed detours no longer stop a guard from choosing another patrol post.
88. Chest alert needs continuous quiet to clear.
89. Citadel patrol goals reserve the guard's full footprint.
90. Both outposts remap authored patrol posts that would otherwise lie inside solid masonry.

## Renderer, movement, and regression tests

91. HUD measurement and rendering agree for typographic text and unsupported glyphs.
92. A prior world face-cull state cannot erase the HUD.
93. A translucent pass cannot suppress the next frame's depth clear.
94. Odd-width capture handles and restores GL pixel-pack state.
95. Direct rendering fallback reports its real scale while retaining the requested setting.
96. Failed MSAA resizing retries allocation instead of reusing stale storage dimensions.
97. Optional creature texture dimensions respect the GPU limit.
98. Repeated atlas failure keeps the working fallback rather than an incomplete texture.
99. Jump and fall displacement no longer depend on the ending velocity of each frame.
100. A slow frame crossing a jump apex checks the ceiling before descending.

## Reproduce the checks

- Native Linux: build with `./build.sh` and use `--no-save` plus verified world assets. Exercise `--verify-world-threads`, `--campaign-sub-play-test`, `--verify-goblin-ai`, `--verify-goblin-animation`, `--preview-menu`, and `--preview-graphics` separately.
- Run `python3 -m unittest discover -s tests -p 'test_*.py'` from the repository root.
- Focused C++ regressions are in `tests/field-panel-test.cpp`, `tests/world-threads-test.cpp`, `tests/survey-navigation-test.cpp`, `tests/menu-frame-input-test.cpp`, `tests/movement-polish-test.cpp`, `tests/campaign-water-polish-test.cpp`, `tests/coastal-shoal-test.cpp`, and the goblin/controller/render smoke suites.
- Do not treat a green Linux run, preview artifact, or synthetic updater fixture as a shipped release.
