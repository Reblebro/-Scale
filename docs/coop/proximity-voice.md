# Encrypted proximity voice: Phase 4
Voice is disabled in an ordinary single-player launch and in co-op unless
the player explicitly supplies a separate key and voice mode. The host also
needs the key to authenticate and relay voice. Game/world transport remains
the existing IPv4 UDP protocol; **only voice frames are authenticated and
encrypted**. Discord invitations do not carry the voice key or relay UDP.
There is no plaintext voice fallback.

## Explicit session setup
Generate a fresh random 256-bit secret for each session and share it only
with intended participants through a confidential channel. Do not post the
key in chat, Discord rich presence, or a public invite. On Linux, for example:
```
umask 077
openssl rand -hex 32 > voice-key.txt
```
On Windows PowerShell:
```
$bytes = New-Object byte[] 32
$rng = [Security.Cryptography.RandomNumberGenerator]::Create()
$rng.GetBytes($bytes); $rng.Dispose()
[IO.File]::WriteAllText("$PWD\voice-key.txt", ([BitConverter]::ToString($bytes) -replace '-', ''))
```
Keep the file private. It is not written or copied by the game. Use the same
fresh key on each consenting peer and the existing per-session admission token.
Add to the already explicit co-op host or join command:
```
--coop-voice-key-file voice-key.txt --coop-voice-mode ptt
```
Default with a key is **listen-only**. PTT uses held V or DualSense physical
touchpad click during active gameplay. PTT reserves that key/click while active.
Open mic requires the separate explicit `--coop-voice-mode open` option.
`--coop-voice-device "device name"` selects an SDL mic by name.
`--coop-voice-no-pitch` disables pitch shift. Losing focus, pausing, disconnecting
or releasing PTT closes capture and discards queued audio. Listen-only never
opens a recording device. Delete or rotate the private key after the session.

## Engineering scope
- 16 kHz mono, 320 samples per 20 ms, independently decodable IMA-ADPCM frames
  (164 bytes payload; 65.6 kb/s codec, plus authenticated header/tag).
- Monocypher 4.0.2 XChaCha20-Poly1305, unmodified upstream source at tag
  0d85f98c9d9b0227e42cf795cb527dff372b40a4. Random nonce prefix from OS CSPRNG,
  monotonic counter; AAD binds sender/route/nonce and the separate admission
  token as public session context. Host checks the claimed sender slot against
  admitted peer before authenticated ciphertext relay. Counter/retired-prefix
  replay rejection and bounded buffering. Group secret authenticates the group,
  not unique identities against another authorized group member; use a fresh
  key every session, and never treat ordinary gameplay UDP as encrypted.
- 38 m radius at 1.50 m, 0.59375 m at 2.34375 cm and 0.0371 m at 1.4648 mm.
  Smooth inverse-square-like attenuation, stereo listener-relative panning,
  voxel ray occlusion, optional two-tap variable-delay pitch shift toward 1.35x
  (approximate, not a formant-preserving vocoder), 450 Hz low-pass when either
  eye is submerged, and short bounded cavity reverb.
- Independent jitter queue capped at 12 frames/peer, adaptive initial playout
  delay, gap concealment, long-gap reset, short in-memory PCM only. No voice
  recording/export/uploads, no witness echo in this phase. Real hardware
  latency/underrun and intelligibility are not established by numeric tests.
- Dummy-only SDL lifecycle proof verifies explicit capture start/stop and
  silence gate without opening a real microphone. Numeric DSP and three-peer
  IPv4 UDP loopback test verifies codec, measured frequency, filter, pan,
  occlusion, bounded playout, authenticated encryption/tampering/replay and
  relay. Actual two-device LAN/WAN and physical mic/Quest require testing.

Third-party source: [Monocypher 4.0.2](https://github.com/LoupVaillant/Monocypher/tree/0d85f98c9d9b0227e42cf795cb527dff372b40a4),
dual BSD-2-Clause/CC0-1.0; included unchanged source and licence in
`src/vendor/monocypher`, using the CC0 option.
