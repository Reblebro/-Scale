# Quest 2 co-op lab (debug APK, not the full desktop renderer)

The native OpenXR lab can explicitly join a seeded modern desktop host using
the same UDP Session, snapshots, authoritative roster, continuous scale,
edit/device schema and encrypted speech frames as the Windows/Linux game.
This path is separate from the original local swimming/sandbox lab. It never
opens or writes the solo save and never hosts. Ordinary launch opens no co-op
socket or audio stream. No account, Discord service or cloud relay is involved.

## Explicit debug launch

Use the desktop host's Co-op & Comms drawer. Copy a **numeric reachable
LAN address** invite (not 127.0.0.1 if the headset is another device). Install
the signed debug APK from the exact verified candidate, not a public release.
Enable the headset's developer/ADB setup and connect the authorized device.
The debug lab accepts a one-shot config in application-private storage rather
than an exported Android Intent (an unrelated app cannot supply a join URL
or mic mode). Replace `INVITE` with the actual copied secret. No secret is
displayed in the headset log. The file is removed before the join attempt.

```sh
adb shell am force-stop com.omnivareth.scale.questlab
printf '%s\n' 'INVITE muted proximity' | adb shell -T 'run-as com.omnivareth.scale.questlab sh -c "cat > coop-join.txt"'
adb shell am start -n com.omnivareth.scale.questlab/android.app.NativeActivity
```

An invite looks like `sc1/192.168.1.23:34567/abcdef1234567890`. A plain
`192.168.1.23:34567` requires the host to explicitly open direct admission.
The host remains the movement and world-edit authority. Both devices must
be on a reachable network. Discord invites use the same secret, not a Discord
relay; live Discord and WAN/NAT traversal have not been certified.

For encrypted voice generate a fresh 32-byte key (64 hex digits) on the
desktop, load the same private key in the host drawer and transfer that file
to the headset with the authorized ADB cable. Do not include it in an invite,
logs or a source repository. Example on Linux, after separately creating
`voice.key` with `openssl rand -hex 32 > voice.key` and loading it on desktop:

```sh
adb shell am force-stop com.omnivareth.scale.questlab
adb shell -T 'run-as com.omnivareth.scale.questlab sh -c "cat > coop-voice.key"'  < voice.key
printf '%s\n' 'INVITE listen proximity' | adb shell -T 'run-as com.omnivareth.scale.questlab sh -c "cat > coop-join.txt"'
adb shell am start -n com.omnivareth.scale.questlab/android.app.NativeActivity
```

Mode is `muted`, `listen`, `ptt` or `open`; route is `proximity` or
`radio`. Listen only never opens the mic. For PTT/open, the owner must
explicitly grant the Android microphone permission in system settings
(or developer ADB permission grant), in addition to selecting that mode.
The native AAudio shared stream must accept 16 kHz PCM I16 (mono capture,
stereo playback), otherwise that direction fails closed. Focus/tracking
loss closes devices and purges speech. No actual headset audio permission
or microphone was exercised in CI. The client discards the private key file
after configuration and wipes the in-memory key on disconnect; speech and
mimicry are not recorded, published, or saved. No Witness voice recording is
implemented in the headset. To leave, close the app; the next ordinary
launch is offline.

## Controls and scope

- Left stick: collision-checked movement (including pitch-directed swimming
  movement); right stick: existing snap/smooth turn. A/B or scale gestures:
  continuous host-visible scaling, bounded at 1.50 m and 1.46484375 mm.
- Right squeeze: crew perch consent, dismount, revive or navigator request
  according to nearby host-owned state; in radio mode it first requests pickup
  of a nearby desktop-dropped handset or places the held handset. Right trigger: host-validated mining;
  X: build request; Y: switch proximity/radio. Left stick click: torch or
  channel cycle (when a radio is carried). Hold left trigger for PTT; hold it
  while clicking the left stick to mute/unmute voice immediately.
- The lab uses the same procedural world seed, local canonical World
  collision, exact nearby terrain edit/roof leaves and validated device
  records. A bounded, rebased GLES local mesh renders the shared avatars and
  radio/tower CPU geometry also submitted by desktop GL/DX12. Scout, Witness,
  North, chest and devices have simplified lab proxies, not the full
  desktop materials, cinematics, authored Fractal interiors, complete
  building/crafting UI or tracked-swimming physics integration. The local
  geometry radius grows with player scale up to 12 m; this is a VR lab,
  not a finished large-world renderer.
- The desktop host can deny motion, edits, crew or radio actions. To give a VR teammate a radio, craft one on desktop, drop it near them, then have them select radio mode and squeeze to pick it up. The
  headset uses authoritative radio hardware; no hardware is invented or
  granted just because radio mode was selected. No desktop save is copied.

## Verification boundary

The portable test runs the exact client against the real desktop session
over UDP, including host correction, seed/leaf/device replication, scaling,
shared mesh generation, encrypted synthetic proximity and radio, PTT gating
and disconnect. The production native desktop Game regression also admits
the exact client and validates a live host edit and encrypted synthetic
spatial audio. The existing desktop GL and WARP captures compare the same
shared avatar/radio art; no claim of pixel-identical hardware renderers.
The signed Android debug APK proves compilation and packaging, not physical
headset LAN discovery, stereo performance, tracking, audio hardware or
latency. The co-op VR lab must be validated on actual Quest 2 hardware
before any headset playability certification.
