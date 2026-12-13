# !Scale | Quest 2 native target

Baseline: Lifebloom 0.8.26 candidate (bff2b5066bd6fcf240c41f76e76b228ea295b389), not an already published desktop release.
Branch: john/quest2-native. Desktop source, saves, launchers and releases unchanged.

Lab 4 is a separate Android ARM64 OpenXR app. It uses the headset runtime, GLES 3, native stereo eye poses and asymmetric projections, and a stationary landmark over a bounded 64 × 64 metre patch of the existing deterministic !Scale terrain height field. The terrain is generated/uploaded once and reused for both eyes. This is a surface-only adapter, not the editable world, original material renderer or complete simulation. It is not the full game, does not use PC streaming, and provides tracked Touch aim markers and neutral-gated 30-degree right-stick snap turns. Right trigger selects an actual rendered terrain triangle within eight metres and marks the hit in world space. Selection is read-only, evaluated once per fresh trigger press, shared across both eyes; no smooth locomotion, mining or construction yet. Head and hands use one rigid tracking transform; original runtime eye poses are submitted to the compositor. Focus or tracking loss disarms snap turn until neutral. CPU submission telemetry is not measured GPU time or displayed FPS. The lab package identity is separate from future production saves. The CI artifact is a debug-signed APK, not a verified headset release.

## Performance and comfort contract

- Baseline 72 Hz (13.89 ms per frame), stretch 90 Hz (11.11 ms). Measure CPU and GPU times independently and sustained thermal behavior on Quest 2. No claimed hardware FPS until tested.
- Runtime-recommended per-eye dimensions; no desktop resolution assumptions. Stereo math must maintain physical tracking and scale eye offsets consistently with world units. Avoid forcing monocular FOV or camera roll.
- The game port requires a GLES shader/texture/target audit, explicit render-to-eye framebuffer support, one simulation update per predicted frame (not one per eye), shared terrain streaming and geometry, controller action/pose bindings, Android assets and app-private save paths.
- No forced camera shake, artificial head motion or motion blur. Snap-turn and seated/standing options before locomotion is enabled. Track loss must not drive movement.
- Use native OpenXR runtime facilities, not a substitute desktop graphics process. No additional service expenditure.

## Verification

Host stereo math, terrain determinism, snap-turn rig and terrain selection tests plus Android build and ARM64 ELF checks gate the lab artifact. Physical session startup, both eye images, head tracking, frame pacing, controls, persistence, and thermal performance require actual hardware. No automated publication to existing desktop channels.
