# One request, five free cloud coding workers, plus Seth handoff

This is an **opt-in draft** for `Reblebro/-Scale`, not a production release pipeline. It leaves stable `main`, existing GitHub releases, saved games and update channels untouched.

## What it does

1. The project owner submits **one GitHub issue** describing a feature or bug. That same issue can be created directly from a connected ChatGPT conversation. Prefixing its title with `[SWARM]` dispatches the team automatically; alternatively applying the `scale-swarm` label dispatches it.
2. GitHub Actions gets the **development candidate** `feature/goblin-fortress-road-rebuild` and asks a free-model OpenCode planning session to split the requested feature into five independent bounded assignments. The fixed roles are world, creatures, graphics, interface and quality. A role that isn't applicable is assigned independent read-only research or verification.
3. Five separate GitHub-hosted Linux runners execute the assignments in parallel. Each gets a fresh checkout, an isolated branch, and no GitHub publishing credential while the model is editing. An agent that modifies files outside its approved scope is rejected.
4. Each worker publishes a separate **draft pull request**, with its model-generated report and its code. Drafts are not merged, released or pushed to `main` automatically.
5. The lead reviews the PRs, checks conflicts and tests integration in dependency order, then offers a single playable candidate for hardware/visual checking.

**Only owner-authored issues activated by the owner are accepted.** The workflow cannot start until this workflow and its Python script are merged to the repository's default branch. The `[SWARM]` title prefix works without creating a label; the optional `scale-swarm` label needs to exist before use.

## Free, not unlimited

The default `opencode/deepseek-v4.1-flash-free` is on OpenCode's currently free list; it may disappear or become rate limited. The runner refuses non-allowlisted or paid model IDs rather than silently charging. OpenCode free model access may require connection to a free account. Do **not** insert a paid model's key or enable auto-recharge. The five hosted runners are free for this public repo under GitHub's normal policy; GitHub and model-provider quotas still apply. Five workers can produce five failed runs or incompatible PRs; no guaranteed fivefold productivity improvement is promised.

Model prompts include public repository code and GitHub issue content, so they leave the local computer. This approach is inappropriate for private secrets or uncommitted private work.

## Seth is a separate sixth worker

The user's current `Seth-Bridge` creates status/report JSON and returns mailbox receipts such as `received_not_interpreted`. It has **not** been shown to execute incoming coding jobs. This workflow intentionally does **not** pretend the sixth agent is working. To activate Seth as a sixth worker, a local Seth receiver must listen for the issue, claim a scoped task, run Seth's actual coding tool on a separate worktree, and publish a draft PR or report. A heartbeat/receipt alone does not count as task execution. Do not execute untrusted issue contents automatically as shell commands.

## Gates and known limitations

- GitHub Actions execution and OpenCode free inference have **not yet been run** for this new workflow. This is a reviewable implementation, not a verified six-agent deployment.
- The planner separates paths by instruction, but it cannot guarantee tasks are logically independent. The lead must inspect overlapping changes, stale bases and behavior before integrating.
- CI compilation, game-model regression tests, in-game fortress screenshots, Xbox/PS5 controller testing and RTX 4060 benchmarks are different gates. Draft PRs are not proof of any of them.
- The development branch is intentionally pinned to the fortress/UI candidate; update its `ref` and PR base after the integration lead has a newer shared development base. **Do not change to `main` just to make Actions work.**
- GitHub-hosted workers have no access to Seth, the user's laptop, local saves or Steam installs. On-host testing must be arranged separately.