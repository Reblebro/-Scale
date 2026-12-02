# Sentinel final convergence handoff

Independent baseline CI run 46802842249, commit 3fa0786972f48a73690ed6756195a68a80e141f0:
- synthetic gyro passed on 30/60/120/240 Hz; yaw delta from 240 Hz at 30 Hz = 0.00807246 radians.
- native instrumented Terra confirmed SENTINEL_MORTALITY event=4. The successful CI job means the old defect reproduced; not that Terra passed immortality.
- Worker 2 lane run 46803763431 (03b94eb6764562c1c4276d277ecb4290910e998c) Linux and Windows passed.
- Worker 4 lane run 46803778573 (861c80766cddf40d3b1f660827d05b994ad080a4) passed. Lane results are not cumulative acceptance.

Latest inspected integration snapshot: 0fc8421281f66458b8d593cbc2d5368c87838575.
Candidate release approval withheld. At this snapshot the cumulative workflow executes --play-test but does not explicitly execute --verify-horror, which contains the million-event production impact stress and persistence assertions. Before publication, Nexus must run the following against the exact integrated source and package, with isolated user directories, fail-closed shell and retained logs:
- Compile/run tests/gyro-context-smoke.cpp and tests/ascension-sentinel-gyro.cpp against the integrated header (adapt the Sentinel test to an intentional API change, if needed). Report synthetic only.
- Compile/run tests/weapon-pose-smoke.cpp and retain rifle-art-smoke screenshots and numerical results. Verify the actual gameplay camera and projectile path, not only helper projections.
- On the existing Linux packaged artifact, run timeout 600 xvfb-run -a ./scale-frontier --software --verify-horror "$TMPDIR/ascension-horror"; require successful exit AND exact marker "Immortality: 1000000 gameplay impact events passed." Retain complete log. No duplicate full build needed.
- Retain native Windows and Linux build, exact asset SHA256, shipped v0.8.24 upgrade and rollback logs; candidate/recovery updater substitution is not acceptable.
- Physical gyro and physical GPU performance remain unverified. Do not report them as passed.
- Baseline-only verify-ascension-sentinel workflow intentionally expects mortality. It must not be used as candidate acceptance or run on candidate with that expected-failure rule.

No release actions taken by Sentinel. Worker 1 owns cumulative workflow and release publication. This handoff records independent observations; no other branch or production source was edited.
