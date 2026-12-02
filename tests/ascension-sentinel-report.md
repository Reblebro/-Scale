# Ascension Sentinel: initial independent findings

Baseline tag v0.8.24 = 5f4eb73a7a119d12155019c21789abd28a11f35a. GitHub Latest metadata reported Windows SHA256 a18a5794ba8487cc5ee85f2af0cafee35859cb3db84100a3a5dbe7719e702161 and Linux SHA256 d7aac7e4c01114601a1bea90ce20cfdaf95c9dd19544081373aa5a25cbc9093c. Metadata is not verification of downloaded bytes.

- Blocker: src/game-expedition.cpp:472-503 reduces witness health to zero, deactivates it and waits for respawn. src/game.cpp:3455-3462 can restore a zero-health legacy save. Worker 5 must address both.
- src/main.cpp:1045-1056 requires focus, capture, a valid sample, aim control and the in-game enable flag; src/game.hpp:337 defaults gyro off. Physical sensor failure not reproduced; Worker 2 should test these gates.
- src/game-expedition.cpp:422-446 constructs first-person offsets in the view basis, then applies yaw/pitch/recoil separately to the model. Existing rifle-art smoke does not exercise the actual camera transform or extreme pitch. Worker 3/4 need full-pitch capture and gameplay alignment.
- Existing stable Linux acceptance hardcodes 0.8.21 -> 0.8.24 and calls candidate updater functions. Do not use it as evidence for the shipped 0.8.24 -> Ascension launcher. Windows test has a shipped mode; do not substitute candidate or recovery mode for mandatory shipped-path validation.
- Baseline Terra native CI run 46742699414 completed success; this does not cover the new Ascension gates.

Independent witness files: synthetic gyro replay at 30/60/120/240 Hz, disposable native direct-damage test (one million events if no failure), baseline-only hosted workflow. No shipping modifications. No physical gyro, comparative performance or historical automatic upgrade certified. Candidate gate remains RED until exact integrated commit, native runtime results, asset checksums, historical shipped upgrade/rollback and hardware gaps are reviewed.
