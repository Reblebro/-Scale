# !Scale 1.7 continuation: Windows distribution gate

Baseline: e08e02aa3c4af4ec3192423ead0e23028cac7bd4 on PR #14. Run 46565149106: all four jobs passed; exact-head Linux and Windows v0.8.24 preview candidate artifacts 15447539556 and 15448825538 remain unpublished. Stable v0.8.21 and preview v0.8.23 are unchanged.

Dedicated QA successor: qa/scale-1.7-windows-distribution, based on the full #14 head (not stable). PRs #10 and #11 are inherited; #7 overlaps fine-mesh/road work and #8 is a separate Vulkan ray-query/DLSS groundwork experiment, not a gameplay backend. No parallel-agent workflow or paid service enabled.

Observed source fault: the Windows updater could check quarantine for the initial catalog tag then replace the tag during stable platform fallback. Preview also selected a Windows-named asset without checking its digest/official URL before comparing releases. Unified final eligible asset selection before version/quarantine checks. Added an executable PowerShell regression with simulated catalog metadata and forbidden download transport.

Added native Windows historical acceptance: actual public v0.8.20 -> v0.8.21 using original shipped updater; v0.7.20 -> v0.8.21 using corrected candidate updater (legacy original behavior remains separate); and published v0.8.23 -> exact baseline v0.8.24 CI artifact using explicitly synthetic preview metadata and a cached ZIP. Stable tests use real production HTTPS downloader with a verified prefix. Tests check real executable identity, full archive hashes, isolated profile, current campaign paths, byte-for-byte test save/settings preservation, snapshot, rollback/quarantine, and actual launcher version. Synthetic marker data does not prove playable-world migration. A path shaped like a Steam library is not actual Steam-managed execution.

New Windows workflow results are pending. Local sandbox has neither network access nor PowerShell. Do not claim success until real runner results; do not merge or publish until remaining real installation/visual/performance gates pass. No mining overhaul while P0 is unresolved.
