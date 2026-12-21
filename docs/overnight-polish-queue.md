# Overnight !Scale polish queue

The review branch is `john/field-journal-water` (draft PR #259). Start from the exact current head. The exact 100-fix starting reference is `b55c137b784c1fbea4a159aef314b4b2679e5b59`; its paired [Windows/Linux CI](https://github.com/Reblebro/-Scale/actions/runs/50732557150) passed. Count only new distinct behavior fixes in `docs/polish-pass-300.md`. This queue is not counted as a fix.

## Pick one independently testable change at a time

1. Save and quit: verify interrupted writes, recovery with readable progress, compatibility across operating systems, and honest UI when a world cannot save.
2. Progression: validate optional routes, full-wallet turn-ins, duplicate reward prevention, and encounters resumed after terrain edits.
3. Controllers and traversal: test focus changes, tap/hold input, entering and leaving water and the scout, and reconnect behavior. Label simulated input separately from hardware tests.
4. Performance: run a repeatable same-seed comparison to uncover actual frame spikes, with the same renderer and resolution. Drop changes that only look faster in code. Report frame-time percentiles and avoid promising 120 FPS based on average frames alone.

Build and test in a disposable profile; never use personal saves. Keep tested work on a draft branch or this staging branch with exact commit, reproduction, and result. The existing hosted draft-branch workflow builds and verifies Windows and Linux. A CI artifact is not a public player update. Do not merge or release unattended.
