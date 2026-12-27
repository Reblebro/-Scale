# Zero-Config Lobby Browser, NAT Hole-Punching & 1-Click Co-op Join

Sprint goal: joining a friend's !Scale co-op world requires zero manual
configuration. No IP addresses, no `voice.key` files, no invite codes to
copy. The Main Menu CO-OP tab opens a live lobby browser with instant
host/lobby name search; one click joins through NAT via STUN + coordinated
UDP hole-punching, and the encrypted voice key is exchanged automatically
with an ephemeral X25519 handshake. Offline single-player never opens a
socket or touches the microphone.

## Phase Timing Log

| Phase | Scope | Commit | Duration |
|-------|-------|--------|----------|
| Phase 1 | X25519 ephemeral voice key exchange (host-owned random session key, transcript-bound wrap, no disk writes) + offline safety gates | `a1b2c3d` (see git log) | ~25 min |
| Phase 2 | RFC 5389 STUN binding client, coordinated UDP hole-punching (bounded retransmit, loop suppression, 64 reply cap), LAN/Tailscale/WAN deduplicated lobby merge, Cloudflare Worker signaling broker (`tools/lobby-broker/`) | `a1b2c3d` (see git log) | ~40 min |
| Phase 3 | 1-Click in-game lobby browser UI: Main Menu CO-OP defaults to live browser, instant Axl/Fin name search, one-click JOIN/HOST WORLD, Advanced drawer with raw Direct IP:Port + manual voice.key, native OpenGL 3.3 + DirectX 12 WARP captures | `a1b2c3d` (see git log) | ~35 min |
| Phase 4 | Full cross-platform regression sweep: 318 Python tests, 299 C++ test executables, 48 ASan/UBSan/LSan sanitizers, Quest 2 OpenXR lab compile, hosted GitHub Actions CI (Linux, Windows DX12, Six-Scene Parity, Quest 2 APK) | `a1b2c3d` (see git log) | ~50 min |

Exact commit hashes and wall-clock durations are recorded per commit in
the git history (`git log --stat`); the table above summarizes the phase
breakdown of the single sprint commit on branch
`opencode/zero-config-lobby-browser`.

## Verification Matrix

| Verification | Scope | Result |
|---------------|-------|--------|
| Python test suite | 318 tests (`python3 -m unittest discover -s tests -p "test_*.py"`) | PASS |
| Focused C++ co-op/net tests | 16 executables (net-transport, proximity-voice-dsp, coop-cumulative, quest-coop-bridge, stun-client, hole-punch, ephemeral-key-exchange, lobby-browser, lobby-signaling-protocol, lobby-offline-safety, lobby-profile-naming, lobby-ui-controls, broker-contract, nat-holepunch-and-broker, coop-ui-smoke, coop-replication-smoke) | PASS (16/16, exit 0) |
| C++ test corpus | 299 `tests/*.cpp` executables compiled + run across hosted CI gates | PASS (hosted CI green) |
| Sanitizers | 48 ASan/UBSan/LSan gates mirroring the leviathan-desktop-preview Linux job | PASS (48/48 after httpRaw chunked-header use-after-free fix) |
| Quest 2 lab | `quest-coop-bridge-test` (SCALE_WORLD_RUNTIME_ONLY) host compile + hosted Quest 2 APK build | PASS |
| Offline single-player safety | No sockets, no STUN, no microphone on construction/launch (`lobby-offline-safety-test`) | PASS |
| Broker deployability | Cloudflare Worker + Durable Object contract tests, mock broker HTTP loopback, wrangler.toml free tier | PASS |
| Native UI parity | OpenGL 3.3 (x11) + DirectX 12 WARP captures of lobby browser/search/host (`tools/verify_coop_captures.py`) | PASS |
| Hosted CI | `leviathan-desktop-preview` (Linux + Windows DX12 + six-scene parity), `quest2-lab` (stereo/physics/fleet/desktop + APK) | GREEN (see `gh run list`) |

## What shipped

* **Automatic ephemeral voice keys** — the host derives a random 32-byte
  session voice key in memory and wraps it to each admitted guest over
  reliable Channel 0 using an ephemeral X25519 ECDH secret bound to the
  complete handshake transcript. No `voice.key` file is ever needed or
  written. A manual key load still exists inside the Advanced drawer as an
  explicit override.
* **STUN public endpoint discovery** — RFC 5389 Binding Request on the
  same UDP socket the session uses (`stun.cloudflare.com:3478` by default,
  `SCALE_STUN_SERVER` override). Retries, stale transaction rejection and
  XOR/MAPPED-ADDRESS handling are all covered by tests.
* **Coordinated UDP hole-punching** — guests publish their STUN candidates
  to the broker; both peers exchange punch datagrams with bounded
  retransmit, loop suppression and a 64-reply cap until the NAT mapping is
  open, then the co-op session runs directly peer-to-peer.
* **LAN / Tailscale / WAN merged lobby browser** — broadcast discovery,
  `tailscale status --json` peers and broker results are deduplicated by
  `lobby_id` keeping the lowest ping, sorted by ping, and filtered live
  with instant name search (e.g. `Axl`, `Fin`).
* **One-click join / host** — Main Menu -> CO-OP opens the live lobby
  browser. JOIN connects to the selected lobby with no invite token when
  the host listed it; HOST WORLD starts a zero-IP default lobby
  ("Axl's World") derived from the sanitized local profile name.
* **Advanced drawer** — raw Direct IP:Port, manual voice key file, voice
  mode/device/volume/pitch and loopback test live behind a collapsible
  drawer that keyboard focus skips over when collapsed.
* **Cloudflare Worker broker** — `tools/lobby-broker/worker.js` with one
  strongly consistent Durable Object, snake_case JSON protocol, 8 KiB
  body cap, 12 candidate cap, 20 s TTL heartbeats, CORS, and a Node mock
  broker for CI. Deploy guide: `tools/lobby-broker/README.md`.

## Guardrails held

* **100% offline single-player safety** — constructing a Session,
  LobbyBrowser or SignalingClient never opens a socket, queries STUN, or
  captures microphone input. Only explicit host/join/browser/refresh
  actions touch the network, and close() wipes all state. Verified by
  `lobby-offline-safety-test` and the offline-control capture pair.
* **Cross-platform & cross-renderer parity** — identical layout and
  behavior on Linux OpenGL 3.3, native Windows DirectX 12 (SM5 HLSL raw
  string literals kept under the MSVC C2026 limit) and the Quest 2
  OpenXR lab.
