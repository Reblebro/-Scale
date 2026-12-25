# Host-owned asymmetric cooperation (Phase 3)
This optional session-only feature does not alter single-player or the saved
world. In an explicit co-op host session, stand at macro size on clear,
supported terrain, face an empty patch, and press **B**. One stone bulkhead
with a real 6.25 cm keyhole and separate rubble block is installed into the
shared voxel world. This is a portable demonstration gate, not a claim that
every existing citadel, root fissure or wreck has been authored with a latch.

* Shrink to 2.34 cm (or 1.46 mm), pass through the keyhole and approach the
  brass latch on its far (+X) face; **E** opens the actual stone barrier for
  everyone. Macro players cannot trigger this latch.
* A macro player approaches the separate rubble from its -X face and presses
  **E** to clear the actual obstacle. At the gate's -X console, **E** activates
  the teal resonance beacon; this is a fixed beacon, not a projectile. It
  becomes a shared 3D light for the keyhole.
* The host independently checks whether each accepted avatar eye is underwater.
  After 45 seconds continuously submerged outside the sub crew, the avatar
  is downed and cannot move, edit, transfer, or operate crew mechanisms. The
  HUD shows relative bearing, vertical separation, physical height and time
  remaining, with a periodic existing radio-like chirp. Approach the casualty
  and press **E**; the host checks distance (scaled to the larger of the two
  bodies, capped at 1.35 m), line of sight and a 35-second deadline. A revived
  player has 15 seconds of grace. On bleedout the host seeks a collision-safe
  point near session start; no unsafe teleport if that search fails.
* The host owns all life state, gate mutations and peer identity resets.
  Reliable control messages carry only an action and target, not positions,
  damage, health or world mutations. Scene snapshots carry bounded status
  and replicated terrain edits provide actual collision.
* The existing single-player expedition health rules, saves and releases
  remain untouched. This is a review-branch feature. No physical WAN, live
  Discord, microphone or GPU hardware test is implied by local/hosted proofs.
