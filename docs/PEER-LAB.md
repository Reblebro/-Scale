# !Scale Peer Lab (desktop preview)

The Peer Lab is a separate two-player test room. It does not load, change, or
save your campaign, register an account, or expose a !Scale network listener.
It demonstrates real shared movement and a cooperative goal, not campaign
multiplayer, combat, or a physics benchmark.

1. Start the Omnivareth peer companion on each machine. It owns the invite,
   network encryption and one private session directory per player. Use the
   directory your own companion created, not the directory of another player
   or one from your Downloads folder.
2. In the game folder, start `./scale-frontier --peer-lab /path/to/session`
   on Linux, or run `& '.\!Scale.exe' --peer-lab 'C:\path to session'` in
   PowerShell on Windows. Quote paths containing spaces.
3. Move with **WASD** or **arrows**. Your pawn is cyan; the peer is violet.
   Stand on **different pads** and both hold **Space** for just over a second.
   The bottom bar fills and the title confirms **Relay charged!**.
4. **Esc** leaves the room; it does not exit the separate companion. Create
   a fresh invite if the companion session has ended. The window title
   distinguishes waiting, connected, lost peer and local write failure.

The standalone game owns only the local simulation. It writes `local.state`
by an atomic replace at up to 20 Hz and reads `peer.state`, produced by the
authenticated companion. File formats are ASCII, up to 64 bytes:

```
SCALE1 <sequence> <x-millimetres> <z-millimetres> <buttons>\n
```

Sequence is unsigned 64-bit and nonzero; coordinates are integers in
[-100000, 100000]. Buttons are 0–3; bit 0 is held interact, bit 1 is reserved.
Single spaces and a terminal LF are required. The lab accepts increasing
sequences, hides stale peers, and drops incomplete relay charge upon loss
of peer input. A lock prevents two game processes sharing a directory.
No peer payload becomes a file path, command, or campaign input. This is a
co-op room for trusted invitees, not a competitive anti-cheat boundary.

## Repeatable verification

On Linux with SDL2 installed:

```sh
bash build.sh
python3 tests/test_peer_lab.py ./scale-frontier --game
```

The fixture starts two real native SDL processes, bridges their snapshots
through temporary local files, and requires both peers to complete the relay.
It does not connect across the internet, prove LAN firewall traversal, or
test voice chat.
