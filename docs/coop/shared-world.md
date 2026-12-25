# Phase 2 shared-world implementation

The explicit co-op entry points for development are:
- Host: `./scale-frontier --windowed --coop-host sc1/192.168.1.10:45870/8f7c2a9d60fe341b`
- Join: `./scale-frontier --windowed --coop-join sc1/192.168.1.10:45870/8f7c2a9d60fe341b`
- Windows uses the same arguments with !Scale.exe. Replace the example private
  IPv4 address and invitation token with the host's actual local address and
  newly generated random token. Do not publish example tokens.
- Host without a save starts a temporary seeded world. An explicitly selected
  save can be loaded as the source but is made read-only before hosting; guest
  sessions cannot open local saves. Session chest stocks and guest inventory are
  ephemeral until durable co-op save semantics are implemented.
- Local network/voice only: this remains review code, not an internet-ready
  encrypted multiplayer release. Use trusted LAN only. Ordinary launch does
  not allocate a co-op session. Discord IPC and discovery primitives are carried
  forward from Phase 1; user-facing launcher/menu controls are later Phase 6.

Host controls the roster, terrain-edit journal, world seed, furniture/roof/door records, solar clock, Scout
location, North position/monitor anomaly, Witness location/pose, and chest ledger.
The host sends 30 Hz sequenced avatar snapshots and bounded reliable world
snapshots; guests apply only validated seed/edit/device envelopes into temporary
replicas. No full untrusted FRONTIER save is loaded. The host validates submitted
movement against scale, speed, collision sweeps, and submitted terrain edits
against line of sight, material availability, protected materials and a rate
limit. The existing host mining/roof/build path produces the authoritative edit
journal; guest terrain requests currently support simple exact voxel edits, not
every shovel/fixture/crafting interaction. Unknown or invalid packets are
rejected, and newly admitted endpoints cannot inherit prior slot inventories.

At the supported shared surface scale (1.50 m to 1.46 mm):
- A micro teammate presses E near a macro teammate to toggle shoulder consent.
  Macro player presses E nearby to carry only a consenting micro teammate.
  Rider can look independently. E requests a collision-checked dismount.
- Shared Scout remains piloted by the host; a full-sized guest near the hatch
  can press E to occupy a navigator location. E requests guarded egress.
- A nearby host-owned session chest is shared: select a terrain material, E
  withdraws, G deposits. Guest stock changes are admitted only by host logic.
- Remote suit geometry, tool, fictional rifle prop and torch position use the
  actual shared Renderer::draw path. Native GL frames and WARP draw-packet
  replay are verification evidence, not proof of a physical GPU or headset.
- Host simulation advances entities; guests render received authoritative
  positions/poses. Shared North warning monitor occurs when host sees the
  Witness near North. No unsupported claim of synchronized every NPC,
  full inventory/crafting, multiplayer firearms, or internet NAT traversal.

Automated `coop-replication-smoke` exercises actual loopback peers, exact scales,
validated world serialization including roof corner samples, chest transactions,
consent and carried transforms, safe dismount, rejected distant edit, Scout
navigator and shared North/Witness scene status. `--coop-render-proof PREFIX`
runs a real loopback peer at a natural Fractal coastal boulder, checks that the production guest Game has applied host seed, shaped roof edit and mounted roof device into its own temporary World, and captures the
actual GL world and render commands for native WARP replay: matched macro control and micro peer, micro ground/shoulder perspectives, third-peer carrier/rider pair and safe dismount. The control hides only remote avatar meshes, retaining the identical chest, lighting and HUD.
