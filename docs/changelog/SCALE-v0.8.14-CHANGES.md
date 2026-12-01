# !Scale v0.8.14 development changes

- View-aware color rendering: cached local mesh spheres computed during `Mesh::upload` and indexed uploads. Conservative transformed-sphere frustum rejection happens before GL state changes. Scale, pitch, yaw and gait are accounted for; a margin protects near-camera geometry and frustum edges. Cut meshes and separate shadow render passes are not subject to this rejection. Invalid/non-finite geometry never triggers culling.
- `drawWitness` now checks an oversized creature envelope before uploading the animated body and submitting the colored parts. No changes to witness movement, AI, targeting, collision, damage or shadow generation.
- Eye geometry keeps the eye spheres deeply embedded in sockets, with a restrained neutral-white interior iris highlight and a small emissive increase (0.12 to 0.20); pupil and outer eye stay dark. No separate screen-space glow, bloom requirement or external ring.
- Adds portable tests for visibility, transforms, invalid values and the eye-light profile.
- Source version and Windows identity/build labels bumped to `0.8.14`; existing stable updater and renderer selection unchanged.

Not a native DX11/DX12 gameplay renderer and not hardware-measured. GitHub stable Latest remains unaffected by this local source snapshot.
