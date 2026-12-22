# !Scale polish pass: 134/300 distinct fixes

This pass starts after [the original 100-fix pass](https://github.com/Reblebro/-Scale/blob/a879cd6cb8fb9d940b7dbf2d408b2696c069abc9/docs/polish-pass.md). The count is a mix of player-facing bugs and measurable engineering improvements. It does not count tests, documentation, instrumentation, or different reproductions of the same problem. These changes are for review, not a release.

## Frame pacing and rendering

1. Microscopic views no longer build full macro meshes for clean, distant tiles already drawn as proxies.
2. Frames with no queued terrain rebuild skip repeated neighbor tile readiness probes.
3. The visible terrain list uses bounded storage instead of growing a vector each frame.
4. The composed scene no longer uploads unchanged postprocess uniform values each frame.
5. HUD sampler and size uniforms are only refreshed when needed.
6. Zero-strength bloom and ambient occlusion do not force a redundant offscreen composite.
7. Frustum side planes are calculated once per camera rather than once per mesh.
8. A draw that needs both cut and frustum checks reuses its transformed bounds.
9. Uniform locations belong to the renderer that created the program, not another GL context.
10. Moved-from meshes are inert instead of trying to draw with invalid ownership.
11. Procedural spheres reuse ring trigonometry and perimeter vertices with byte-identical geometry.
12. Procedural tubes reuse adjacent radial calculations with byte-identical geometry.

## Save and world selection integrity

13. Explicit saves flush the staged campaign before replacing the previous copy.
14. The autosave timer does not repeatedly rewrite a paused campaign.
15. Autosave failure is visible and recovery is announced when writes succeed again.
16. Closing the window after a failed save leaves the campaign running.
17. Unreadable existing paths are not mistaken for missing saves.
18. A malformed or duplicate scout record cannot be silently overwritten.
19. A malformed or duplicate position record cannot silently reset progress to camp.
20. A malformed or duplicate seed record cannot persist a campaign against unintended terrain.
21. A malformed terrain record cannot be silently discarded and overwritten.
22. A premature terminator with extra data cannot be mistaken for a complete campaign.
23. Windows line endings no longer block Linux from reading a valid campaign.
24. A stored inventory stack above the usual limit clamps to the cap rather than vanishing.
25. Two simultaneous registrations cannot choose the same name in different slots.
26. Stale single-world deletion cannot erase another world that has reused that path.
27. Clear-all is rejected if world membership has changed since confirmation.
28. A zero-byte save cannot be launched as if it were a valid existing campaign.
29. A stale removed row cannot silently start a fresh campaign.
30. A stale row that points to a reused slot cannot start the replacement campaign.
31. A parked pending save is preserved when the primary campaign is missing.
32. A sole migration backup is preserved rather than presenting a misleading fresh start.
33. A corrupt explicit seed cannot silently launch the default terrain.
34. Game launch retains its exclusive picker lock from validation through construction.
35. A stale wardrobe staging file cannot be overwritten by a new save attempt.
36. Non-regular wardrobe profile paths are rejected consistently.
37. An invalid equipped or unlock state cannot poison the next wardrobe profile.

## Progression and encounters

38. Already-paid survival waves cannot respawn threats from a stale save snapshot.
39. An ahead-of-ledger wave reconciles to the next committed receipt instead of stalling.
40. A maxed-out campaign cannot revive a stale hostile wave.
41. Blocked wave spawn anchors can recover onto nearby supported ground.
42. A map without reachable footing defers the encounter rather than retrying every frame.
43. Coastal survey placement can try a second valid basin when the nearest cannot reach a safe landing.
44. A finished quest unlocks the Workshop even if a full wallet is delaying its reward.
45. Expedition creatures restored after terrain edits start on standable ground.
46. A relocated saved creature retains health and cooldown instead of respawning freshly healed.
47. An empty spawn ring on reachable footing does not mark a ghost wave as active.

## Controls and window behavior

48. A sampled controller disconnect cancels an open touch wheel.
49. Duplicate delayed touchpad Up events cannot confirm twice.
50. Complete button taps between samples still register for menus and gameplay.
51. Short taps are accepted during armed remap capture.
52. Connecting another controller does not steal control from a still-connected controller.
53. Concurrent keyboard or gamepad settings writes no longer share one staging file.
54. A failed input configuration write cleans up its own partial staging file.
55. Focus loss immediately cancels stale touch, remap and hold state.
56. A View hold interrupted by a controller swap cannot execute on the replacement device.
57. Very short View taps still open the normal inventory action.
58. Mouse buttons mapped to grow or shrink reach the same game action as keyboard mappings.
59. Explicit Right Alt bindings do not also trigger the hardwired flight chord.
60. Alt-tabbing no longer runs hazard or survival timers while the game is unfocused.
61. High-resolution menu scrolling no longer advances a full row for every tiny touchpad pulse.

## Water and scouts

62. Boarding and the mooring route target the rendered hatch, not the center of the hull.
63. Exit obstruction checks start at the actual hatch.
64. A rotated diagonal exit cannot put the swimmer back inside the hull.
65. Scout collision preserves the safe part of movement before contact.
66. A flooded surface film is not accepted as navigable water with the keel still dry.
67. Fish test rendered tail, fin and body clearance rather than simpler undersized bounds.
68. Standing up in a narrow shoreline band no longer oscillates between land and swimming.
69. An invalid swimmer axis does not erase input on the other axis.
70. One invalid scout input cannot freeze healthy axes, drift, or coasting.
71. Excess inherited scout velocity cannot skip a thin underwater obstacle.
72. Fish cannot visually detect a swimmer through solid dividers.
73. A restored scout berth checks the same hull and keel requirements as ordinary navigation.

## Goblins and settlement terrain

74. Social prompts display the active controller mapping.
75. A fixture cannot leave an apparent social action that can't be performed through it.
76. An actual door or fixture blocks chest interaction.
77. Chest interaction respects the scale at which the chest can be seen.
78. Chest interaction does not initialize incomplete settlement state.
79. Aiming at a visible chest selects that chest rather than the nearest chest to player feet.
80. Suspicion decays while the relevant goblin group is outside active simulation.
81. City footprint calculations are shared across one settlement edit batch.
82. Foragers in both outpost templates start clear of lookout masonry.
83. Terrain-trapped guards can recover sideways to loaded, supported ground.
84. NPC collision waits if its full footprint overlaps an unloaded tile.
85. Small-scale grounded guards no longer accumulate false falling at 120 Hz.

## Second tranche: save recovery, controls, water and encounters

86. An invalid or repeated terrain mode cannot silently switch a saved campaign to different terrain.
87. An invalid lesson or progression-state line cannot reset campaign progress and then overwrite the save.
88. An invalid realm position cannot overwrite a campaign as if the player were on the surface.
89. Conflicting realm return points cannot overwrite the saved route back.
90. A malformed realm block edit cannot be silently discarded and overwritten.
91. A malformed fine-scale realm structure cannot be silently discarded and overwritten.
92. A duplicate inventory stack cannot erase the original stack and then replace the underlying save.
93. A touch that moves away and back between polls no longer counts as a stationary wheel hold.
94. A single non-finite touch timer update no longer cancels an otherwise valid wheel hold.
95. A controller Jump press released between polls still jumps or commands ascent without replaying menu input.
96. Intentional movement and passive drift now respect intervening dry cells even between two wet swimmer positions.
97. Rising and diving swimmers no longer skip intervening dry shelves between wet samples.
98. A scout can't skip a sampled dry gap between two otherwise navigable pools.
99. A resumed partially cleared wave can't pay out by deleting survivors that no longer fit on the edited terrain.
100. Flooded tiles aren't picked as solid anchors for expedition waves.

## Third tranche: clearer recovery, hot remaps and renderer overhead

101. Players in a protected read-only recovery session still see that progress won't save after the ordinary startup toast expires.
102. Steam Input changing an active controller's mapping cannot replay a held physical button as a new gameplay press.
103. An interrupted world registration is visible and reclaimable with explicit confirmation instead of silently reserving a slot forever.
104. x86 mesh uploads recompute identical culling bounds with a packed reduction, reducing CPU work without changing geometry.

## Fourth tranche: safer legacy migration

105. Save loading inspects the source before opening it, rejecting unsupported file types and bounding header reads rather than trying to read an unsuitable source.
106. A valid modern campaign with Windows line endings no longer creates an unnecessary legacy backup when opened on Linux.
107. Legacy campaigns cannot migrate and overwrite the original if a complete, verified backup cannot be placed; interrupted staging does not prevent a fresh backup attempt.

## Fifth tranche: Linux update activation recovery

108. A damaged pending-update marker no longer aborts offline activation or repeatedly poisons startup; the bad marker is cleared without quarantining a release.
109. Once Linux has switched the active install pointer, cleanup or directory sync errors no longer misreport activation as failed or quarantine the active version. The exact startup rollback receipt is preserved.

## Sixth tranche: Linux rollback and manifest recovery

110. A failed build is not reactivated on the next launch when a stale pending marker survived cleanup. A separately staged newer version still activates.
111. Rollback distinguishes a failed pointer write from sync failure after the pointer switched, and still records quarantine and rollback status if receipt cleanup or logging fails.
112. Startup recovery and confirmation reject corrupt, oversized, or non-ASCII marker data without crashing or modifying the active version.
113. Linux still locates a valid installation and resolves its channel when the bootstrap manifest is valid JSON but has the wrong structure or version type.

## Seventh tranche: Windows release selection and rollback

114. Windows keeps an installation explicitly set to stable on that channel even when the active copy carries preview metadata. A legacy base with no channel can still inherit an opt-in preview.
115. Windows offline startup refuses to reactivate a quarantined version from a leftover pending marker, leaving the prior game and saved data intact.

## Eighth tranche: campaign restore

116. A nested campaign missing a parent return point opens with safe ascent fallback and cannot overwrite the damaged save.
117. An upgraded rifle magazine restores its saved ammunition even if that line is read before the capacity upgrade, still capped by capacity and reserves.
118. Invalid or duplicate faction reputation records no longer silently erase or replace earned clan trust and then overwrite the original campaign.

## Ninth tranche: Linux update concurrency

119. The Linux launcher does not start its own background download during an unconfirmed first launch, preventing that download from blocking immediate rollback.
120. Linux update checks read the active version and channel under the update lock, so activation between inspection and locking cannot restage the version that just went active.

## Tenth tranche: controller handoff

121. Releasing the D-pad in a menu cannot promote sub-threshold analog stick input into an auto-repeat. A deliberately held stick in the same direction still takes over without a duplicate step.

## Eleventh tranche: Windows first-launch recovery

122. The Windows launcher also skips its own background check while the selected version has an unconfirmed first launch, preventing its worker from taking the lock needed for rollback.

## Twelfth tranche: persistent encounters

123. A malformed or duplicate goblin record cannot turn a defeated, looted guard back into a fresh target and overwrite the original campaign. Older records without the optional Witness flag still load normally.

124. A conflicting or unreadable construction mount no longer silently gets dropped and rewritten on the next save. Recovery keeps the first valid mount and original file; the retired lesson port still migrates out of old campaigns.
125. A duplicate or malformed portal record cannot silently delete or override the first valid placed portal. An explicitly removed portal still stays removed after loading.

126. A quick controller sprint tap between two input polls now activates the sprint latch. It remains off when entering a menu or after focus loss until a new gameplay input.

127. The scout chooses a reachable shallow berth behind the swimmer over a deep forward pocket. When the rear route is obstructed, it still finds the safe deeper berth.

128. If the stable Windows endpoint advertises a draft or prerelease, the picker displays “NO STABLE RELEASE” instead of staying stuck on “CHECKING GITHUB.” It caches the rejection briefly without staging anything.

129. Swimming onto a bank no longer spawns the scout from dry land or consumes its berth-search cooldown. An active swimmer can still find the scout.

130. Malformed or duplicate reward-roll records no longer silently change the loot sequence or clear its cooldown. Recovery preserves the original save and the first valid record.

131. A sprint or crouch button carried through a pause no longer combines with a fresh press to change day into night. A deliberate two-button shortcut continues to work.

132. The warning beacon uses its physical location for quest interaction instead of the center of camp. The eastern approach now works without widening the aiming or line-of-sight rules.

133. Changing the selected world with a click, keyboard, or controller clears fractional trackpad input from the previous selection. Continuous trackpad scrolling still accumulates normally.

134. Saving while piloting the scout checks placed furniture as well as terrain when choosing a swim exit. If a plank obstructs the preferred exit, the save uses another clear exit.

## Native benchmark

Same ThinkPad, 240-frame citadel benchmark with three guards, 1280 × 720 drawable and 75% render scale. Before and after runs used the same content and native renderer. The comparison was made at the terrain-proxy change, before incorporating the rest of this pass.

| Metric | Before | Terrain proxy |
| --- | ---: | ---: |
| 99th percentile frame time | 129.0 ms | 50.5 ms |
| 99th percentile terrain chunk time | 108.7 ms | 26.6 ms |
| Average FPS | 50.7 | 51.4 |

This practical improvement is fewer long stalls, not proof of a sustained 120 FPS. A single pair of runs is not a general hardware benchmark.
