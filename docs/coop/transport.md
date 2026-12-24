# Phase 1 transport boundary

The co-op stack is opt-in: constructing a socket, lobby or Discord RPC object
does not initialize Winsock, open UDP or IPC, access the microphone, or touch a
save. The lobby owns a single nonblocking socket and at most three remote peers.
Host mode requires an explicit bind address, random invitation token, and
explicit flags for discovery and open direct-IP admission. A LAN offer is valid
briefly only for the discovery endpoint/nonce. Direct invitation and Discord
join secrets carry the host address and token. Sessions verify the datagram
source endpoint and session identifier before injecting data into peer state.

* Channel 0: reliable ordered bounded control frames, duplicate suppression,
  acknowledgments, retry, backpressure and atomic bounded snapshot assembly.
* Channel 1: sequenced transforms; interpolation in world coordinates and
  logarithmic scale. No extrapolation past the newest sample.
* Channel 2: independent low-latency sequenced voice payloads.
* Idle keepalives and timeout; failed or expired sessions release slots.
* Local Discord RPC uses application ID 1585444364585410613 and opt-in IPC,
  not an embedded OAuth token. Join events are validated as invitations, not
  executed automatically. The player must explicitly choose to join.
* UDP simultaneous punching works only when both peer endpoints are known and
  reachable. No hosted rendezvous, STUN, TURN, UPnP, external account access or
  automatic traversal of carrier-grade/symmetric NAT is claimed.
* This initial transport is plaintext and its tokens are admission identifiers,
  not cryptographic encryption/authentication. Limit current testing to trusted
  LAN/loopback and never send private voice over an untrusted network until an
  authenticated encrypted transport is added. Do not expose user details in
  Discord presence unless explicitly enabled.
* Snapshot assembly is generic byte transfer; Phase 2 must implement game-world
  schema validation, authoritative edit application and a separate replica,
  with no writes to the owner's existing single-player save.

Run `net-transport-test` on Linux and Windows. The hosted Linux test also
creates and tests a private synthetic Discord IPC socket, with no real Discord
application or Internet session. The local cloud sandbox denies AF_UNIX sockets;
the local compile explicitly uses SCALE_SANDBOX_NO_AF_UNIX only there. CI
must run the default fixture without that flag. Local LeakSanitizer is blocked
under ptrace; hosted Linux must run with detect_leaks=1.
