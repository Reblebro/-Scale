# Phase 8 cumulative gate

All previous native and hosted gates remain required. The final sweep adds:

* Four actual IPv4 loopback peers: 80 authenticated synthetic PCM frames per
  sender, receive queues capped at 24, slot timeout with queued-PCM purge on
  host and guests, fresh identity in the same slot and no inherited consent,
  then abrupt host loss with disconnected voice key/queue closure. A new
  explicit join (and fresh opt-in) is required after a timeout.
* 25,000 malformed wire packets across transport, encrypted voice and ADPCM;
  every single bit of a valid authenticated frame is independently flipped
  (1,664 attempts); all mutations fail authentication, while the original
  succeeds once. 200 repeated 18-frame jitter bursts, twelve-frame queue cap
  and reset. Strict Linux and MSVC, plus ASan/UBSan/LSan on hosted Linux.
* The actual SDL audio queue test explicitly selects and **verifies the dummy
  driver before opening capture**. Overflowing synthetic silent capture is
  cleared; 4,096 output write attempts enforce a byte-exact three-block queue
  cap (including partial blocks), clamp finite samples, replace non-finite
  samples with silence, and exercise stop/purge and reopen. The archive's
  actual executable also runs this proof on Windows and Linux. A standalone
  Linux test also runs with ASan/UBSan/LSan. No microphone hardware or external
  voice service is used.

Timeout invalidates the guest's voice context and key, purges pending PCM and
world snapshots, and refuses voice enablement while no socket is open.
Roster identity changes (as reflected by the host's radio epoch) purge stale
queued voice and interpolation on guests as well as the host. This does not
claim individual voice authentication, Internet relay or real microphone
latency. Existing group-key authentication and explicit consent still apply.

The OpenXR header fetch has three bounded retries for transport failure;
all three exact pinned SHA256 values remain mandatory without exception.
