# SENTINEL independent acceptance checkpoint (S1–S3)

Scope: Leviathan/Continuum, SOQA Rev 002. This is a W12 witness, not the authoritative Nexus ledger or final SOQA approval. The independent W7 candidate is pinned, not assumed merged.

## Exact evidence
- Lab 10 base: `8641c5ce919920fab8f29ab4a3a8210f2ef746ae`; original physics/stereo/ARM64 run 49448516179 passed.
- Baseline oracle tree: `0b66d6ec64390474885897049b4131347cfb5bba`, [run 49457344801](https://github.com/Reblebro/-Scale/actions/runs/49457344801), reference job 152245567262 passed including ASan/UBSan; strict cap job 152245567738 failed. 416 reference checks.
- W07 candidate `2a6ac8c586842c79376ab600b1d12658c60af638`, independent runner tree `ab8ff86dde777c0433f62d515131de1ebeeffc50`, [run 49457500148](https://github.com/Reblebro/-Scale/actions/runs/49457500148), job 152246084975 passed. 416 reference checks plus 22 advanced-water checks and advanced-water ASan/UBSan. Strict cap passes by rejecting an invalid candidate; no threshold change.
- Nexus convergence candidate observed at `4562e31ceeaa9a2e110acd06db35c99f7af3f113`: run 49457400921 physics and stereo jobs passed; APK was still in progress at inspection. W12 oracle not yet executed on that candidate. [Nexus board #67](https://github.com/Reblebro/-Scale/issues/67), [Dipper defect #68](https://github.com/Reblebro/-Scale/issues/68), [W07 PR #69](https://github.com/Reblebro/-Scale/pull/69).

## Reproducible protocol
Ubuntu 24.04 hosted runner, g++ 13.3.0, C++20, -O2 -Wall -Wextra -Werror. Sanitizer build uses -O1 -g -fsanitize=address,undefined -fno-omit-frame-pointer. The ordinary oracle includes fixed seed 0x53454e54, independent discrete Fourier potential and solenoidal velocity fields; 12 cubed cells, cell sizes .25, 2 and 8 m. Tests use SI units. No production edits, no physical device measurements.

```sh
c++ -std=c++20 -O2 -Wall -Wextra -Werror tests/leviathan-sentinel-oracle.cpp -o /tmp/sentinel
/tmp/sentinel
/tmp/sentinel --strict-pressure-cap
# On a candidate with W07 WaterFlow::advance only:
c++ -std=c++20 -O2 -Wall -Wextra -Werror tests/leviathan-sentinel-bounded.cpp -o /tmp/sentinel-bounded
/tmp/sentinel-bounded
```

| Reference / preregistered tolerance | Lab 10 | W07 candidate |
|---|---|---|
| Manufactured projection: 1e-6 m/s velocity error, 1.01e-8 s^-1 divergence, momentum abs 1e-6 N s + 1e-12 of initial norm | pass | pass; max velocity error 1.035e-13 m/s, divergence 2.772e-13 s^-1 |
| Unit sphere cap and Archimedes increment: 1e-12 fraction / m/s | pass | pass |
| 64 seeded drag cases: 1e-9 N s impulse/boost, 1e-8 N s momentum, no energy gain beyond 1e-9 J | pass | pass; max momentum residual 3.750e-12 N s |
| Forced one iteration: reject or divergence <=1.01e-8 s^-1 | FAIL: accepted .0411950718714 s^-1 | pass: rejected |
| Rejected advance: zero advanced time, identical water velocity and pressure | unsupported | pass: both pressure and CFL budget exhaustion |
| Uniform current .1 m, 30 m/s, 1/120 s, CFL <=.8 | advance unsupported | pass: four substeps, max .79 |
| Viscous shear discrete eigenmode <=1e-12 m/s | advance unsupported | pass: 5.551e-17 m/s; continuum approximation error 2.2824e-5 m/s |

Host timing, 120 samples, three 40-tick repeats of legacy step, 1,728 cells, 1/3 s simulated per repeat: Lab10 p50/p95/p99 .363639/.409024/.499143 ms; W07 .44424/.488763/.514582 ms. Distinct runners, no controlled comparative performance conclusion. W07 oracle process peak RSS 4520 KiB, not incremental solver allocation or gameplay memory. Timing does not measure the complete frame, actual headset, or the new advance() performance.

## Initial collective gate matrix (partial checkpoint)
| Milestone | Evidence / verification boundary | State |
|---|---|---|
| Leviathan A | Lab10 reference; Nexus integer clock candidate physics/stereo job pass; contact/constraint integration separate | partial |
| Leviathan B | W07 periodic projection/transport verified on isolated candidate; no independently verified production moving-solid reaction, open boundary or shared actor caller | partial |
| Leviathan C | Lab10 native ARM64 build and tracked host replay; physical headset unavailable; newer clock candidate APK pending at inspection | partial |
| Leviathan D | isolated wake/hull/creature history does not prove one swimmer-creature-hull runtime | incomplete |
| Continuum A | Lab8 and W02 residency branch historical/department evidence; exact integrated repeated traversal and offscreen water witness pending | incomplete |
| Continuum B | historical save and continuous-region acceptance for new physical state pending; no new save format accepted | incomplete |
| Convergence | exact W01 cumulative tests with all dependencies, platform evidence and independent Dipper review | incomplete |

No fidelity claim beyond quantitatively tested reduced-order periodic and spherical models (F2 for these verified reference tests). This is not F3/F4/F5 certification of a living ocean. No graphics or publication authority. W01 owns integration; W07/W10 own solver/reaction; W12 requests independent review of the new oracles and candidate-specific retest after adoption. Local clone DNS blocked; CI is the observed native execution environment, not owner hardware.
