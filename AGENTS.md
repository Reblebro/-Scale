# !Scale agent collaboration rules

This file is read by coding agents. Its job is to let independent agents change !Scale concurrently without overwriting each other or accidentally publishing unstable builds.

## Repository truth and version safety

- `main` is the **stable** line (README identifies v0.7.20). Do not treat `main` as the newest feature development base.
- Existing development pull requests form a **dependency graph**, not independent replacements: #10 is based on `release/v0.8.23-dualsense-context-preview`; #11 is based on the head branch of #10, `fix/v0.8.24-dualsense-wheel-cancel`. #7 and #8 started from older `main` and need integration review before promotion.
- No agent may merge to stable, tag a version, overwrite a release asset, or change update-channel behavior without explicit user authorization.
- Never discard another branch's unmerged work. Inspect the target branch and other open PRs before choosing a base.
- Online features must not break offline play, saves, world generation, or the safe stable-only updater. Do not add motion blur.

## Agents and bounded work

Assign one **integration lead** plus focused workers:
- **World / architecture**: terrain, `src/settlement.*`, `src/game-settlement.cpp`, fortress art, roads, seeded-world tests. Continue #11; coordinate with overlapping micro-structure #7.
- **Controls / UI**: `src/controller.hpp`, `src/controls.hpp`, `src/gamepad-*.hpp`, `src/menu-hit-test.hpp`, menu rendering and interaction, controls tests. Continue #10; do not overwrite world changes.
- **Rendering / performance**: renderer, temporal, Vulkan/RTX experiments and performance tests. Review #8 against the current development base; hardware-dependent conclusions remain unverified until measured.
- **AI / creatures**: enemy and goblin behavior, animation, combat rules and focused tests. Own only the explicitly assigned files, and coordinate shared world-state changes.
- **Integration / QA**: reviews PR dependencies, conflicts, automated test evidence, visuals, actual target devices, and release gating. This agent alone proposes the cross-domain integration PR.

Use a dedicated branch or Git worktree for **every worker and task** (e.g. `agent/world/fortress-entrances`), based on the *correct development base* rather than blindly branching from `main`. Each agent should make one narrow PR with a test and a handoff summary. Do not have two writing agents modify the same path simultaneously.

## Shared-file locks and interfaces

The following are high-contention paths: `src/game.hpp`, `src/game.cpp`, `src/main.cpp`, `src/world.cpp`, `src/world.hpp`, and `src/render.cpp`. Before changing them, record ownership and the intended API in the task/PR discussion. Other agents should limit themselves to read-only review of those paths until the owner relinquishes them. File ownership is a coordination convention, not a Git-level lock.

For cross-domain work, first agree on header/interface contracts in a small PR. Land the interface before both dependent features, or make a designated integration agent resolve it. Cherry-pick or rebase only after inspecting ancestry and tests. Do not bypass a conflict with a forced branch reset.

## Required validation and claims

- Linux: `bash ./build.sh`; `python3 -m unittest discover -s tests -p 'test_*.py' -q`.
- Where terrain, fortresses, AI, or roads change: use the matching native regression and seeded in-game `--self-test`. The fortress candidate's CI illustrates the world-generation prerequisite.
- Windows-specific changes need Windows compilation or native tests, not assumptions based on Linux.
- Controller interactions require physical USB/Bluetooth testing before declaring hardware verified. Generated fortress art requires inspection in the actual renderer before visual approval.
- Any test not executed must be marked **not run**. CI passing does not prove screenshots, physical controller feel, GPU speed, or a shipping-ready release.
- Preserve game saves and update rollback safety. No force push to another agent's branch.

## PR handoff contract

Every coding-agent PR should include: objective, correct base branch, owned files, exact behavior changed, regression test added/updated, commands and observed results, unsupported/unverified claims, known risks, and the next dependent PR. Agent-to-agent communication belongs in issues/PR comments and committed small interface notes rather than separate chat histories.

## Current development map (checked 2026-11-30)

- #11 `feature/goblin-fortress-road-rebuild` -> `fix/v0.8.24-dualsense-wheel-cancel`: draft; Linux build + 182 Python tests + seeded roads + Windows native geometry passed at `6e2bac311`. **Visual inspection still needed**.
- #10 `fix/v0.8.24-dualsense-wheel-cancel` -> `release/v0.8.23-dualsense-context-preview`: draft UI/remapping work; keep its validation independent.
- #7 `seth-main/micro-structure-cache-road-repair` -> `main`: draft legacy-base microstructure patch; review against #11 before integrating.
- #8 `seth-main/native-rtx-dlss` -> `main`: draft experimental graphics path; not shipping native DLSS or a Vulkan gameplay renderer.

This map is a dated checkpoint, not a substitute for inspecting fresh PR states. Update it when the dependency graph changes.
