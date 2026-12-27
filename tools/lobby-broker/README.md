# !Scale lobby signaling broker

Zero-config co-op lobby search uses a tiny Cloudflare Worker backed by one
strongly consistent Durable Object. It stores only public lobby metadata and
short-lived UDP punch candidates; no voice key material and no world data ever
reach the broker. Records expire after 20 seconds without a heartbeat.

## 1-minute deploy

```sh
cd tools/lobby-broker
npx wrangler login        # one-time browser login
npx wrangler deploy       # prints https://scale-lobby-broker.<you>.workers.dev
```

Set that URL in your environment (or the launcher) as `SCALE_LOBBY_BROKER`:

```sh
export SCALE_LOBBY_BROKER="https://scale-lobby-broker.<you>.workers.dev"
```

The game defaults to `https://scale-lobby-broker.workers.dev`; override it with
`SCALE_LOBBY_BROKER` when you deploy to a different subdomain. Set it to `off`
to operate LAN/Tailscale-only with no WAN signaling. Cloudflare's
`stun.cloudflare.com:3478` is used by default and can be replaced with
`SCALE_STUN_SERVER=host:port`.

## Local mock (CI / manual)

```sh
node tools/lobby-broker/mock-broker.mjs --port 8787
SCALE_LOBBY_BROKER=http://127.0.0.1:8787 ./scale-frontier
```

## Routes

* `GET /health`
* `POST /v1/register` — requires `lobby_id`, `lobby_name`, `host_name`,
  `player_count`, `max_players`, `scale_mode`, `version`, `listed`,
  `last_heartbeat`, plus `address`/`candidates`. Returns pending guest
  candidates for the host.
* `POST /v1/heartbeat` — refresh a lobby's TTL and player/list metadata.
* `POST /v1/candidates` — guest publishes its STUN candidates; both roles
  receive `{host:[...], guests:[...]}`.
* `GET /v1/lobbies?q=name` — listed, unexpired lobbies filtered by lobby or
  host name (case-insensitive substring, e.g. `q=Axl`).
* `POST /v1/unregister`

CORS is enabled for browser clients; bodies are capped at 8 KiB and candidate
lists at 12 IPv4 `host:port` entries.
