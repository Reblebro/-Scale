// Shared lobby signaling protocol for the Cloudflare Worker and local mock.
// State is intentionally tiny: one strongly consistent store (a single Durable
// Object in production, an in-memory Map in tests/mock). Records expire unless
// the host keeps heartbeating, and only "listed" lobbies are searchable.

export const REQUIRED_FIELDS = [
  'lobby_id', 'lobby_name', 'host_name', 'player_count', 'max_players',
  'scale_mode', 'version', 'listed', 'last_heartbeat',
];
export const LOBBY_TTL_MS = 20000;
export const GUEST_TTL_MS = 20000;
export const MAX_BODY_BYTES = 8192;
export const MAX_CANDIDATES = 12;

const IPV4_PORT = /^(?:(?:25[0-5]|2[0-4]\d|1?\d?\d)\.){3}(?:25[0-5]|2[0-4]\d|1?\d?\d):(\d{1,5})$/;

export function createStore() {
  return { lobbies: new Map(), guests: new Map() };
}

export function hydrateStore(raw) {
  const store = createStore();
  if (!raw || typeof raw !== 'object') return store;
  for (const [id, lobby] of Object.entries(raw.lobbies || {})) store.lobbies.set(id, lobby);
  for (const [id, guests] of Object.entries(raw.guests || {})) {
    if (!guests || typeof guests !== 'object') continue;
    store.guests.set(id, new Map(Object.entries(guests)));
  }
  return store;
}

export function serializeStore(store) {
  return {
    lobbies: Object.fromEntries(store.lobbies.entries()),
    guests: Object.fromEntries([...store.guests.entries()].map(
      ([id, guests]) => [id, Object.fromEntries(guests.entries())],
    )),
  };
}

function cleanString(value, max) {
  if (typeof value !== 'string') return null;
  const text = value.replace(/[\u0000-\u001f\u007f]/g, '').trim();
  if (!text || text.length > max) return null;
  return text;
}

function cleanCount(value) {
  if (typeof value !== 'number' || !Number.isFinite(value) || !Number.isInteger(value)) return null;
  if (value < 1 || value > 4) return null;
  return value;
}

export function validAddress(text) {
  if (typeof text !== 'string' || text.length > 32) return false;
  const match = IPV4_PORT.exec(text);
  if (!match) return false;
  const port = Number(match[1]);
  if (!Number.isInteger(port) || port < 1 || port > 65535) return false;
  return true;
}

function cleanCandidates(list) {
  if (list === undefined) return [];
  if (!Array.isArray(list)) return null;
  const out = [];
  for (const item of list) {
    if (!validAddress(item)) continue;
    if (!out.includes(item)) out.push(item);
    if (out.length >= MAX_CANDIDATES) break;
  }
  return out;
}

function validateLobby(body) {
  if (!body || typeof body !== 'object' || Array.isArray(body)) return { error: 'JSON object required' };
  for (const field of REQUIRED_FIELDS) {
    if (!(field in body)) return { error: `missing required field: ${field}` };
  }
  const lobby_id = cleanString(body.lobby_id, 64);
  const lobby_name = cleanString(body.lobby_name, 64);
  const host_name = cleanString(body.host_name, 48);
  const scale_mode = cleanString(body.scale_mode, 24);
  const version = cleanString(body.version, 24);
  const player_count = cleanCount(body.player_count);
  let max_players = cleanCount(body.max_players);
  if (!lobby_id) return { error: 'invalid lobby_id' };
  if (!lobby_name) return { error: 'invalid lobby_name' };
  if (!host_name) return { error: 'invalid host_name' };
  if (!scale_mode) return { error: 'invalid scale_mode' };
  if (!version) return { error: 'invalid version' };
  if (player_count === null) return { error: 'invalid player_count' };
  if (max_players === null) return { error: 'invalid max_players' };
  if (max_players < player_count) max_players = player_count;
  if (typeof body.listed !== 'boolean') return { error: 'invalid listed' };
  if (typeof body.last_heartbeat !== 'number' || !Number.isFinite(body.last_heartbeat) || body.last_heartbeat < 0)
    return { error: 'invalid last_heartbeat' };
  const candidates = cleanCandidates(body.candidates);
  if (candidates === null) return { error: 'invalid candidates' };
  let address = null;
  if (body.address !== undefined && body.address !== '') {
    if (!validAddress(body.address)) return { error: 'invalid address' };
    address = body.address;
  }
  if (!address && candidates.length) address = candidates[0];
  if (!address && !candidates.length) return { error: 'address or candidates required' };
  if (address && !candidates.includes(address)) candidates.unshift(address);
  return {
    record: {
      lobby_id, lobby_name, host_name, player_count, max_players,
      scale_mode, version, listed: body.listed, last_heartbeat: body.last_heartbeat,
      address, candidates: candidates.slice(0, MAX_CANDIDATES),
    },
  };
}

function prune(store, now) {
  for (const [id, lobby] of store.lobbies) {
    if (!Number.isFinite(lobby.expires_at) || lobby.expires_at <= now) {
      store.lobbies.delete(id);
      store.guests.delete(id);
    }
  }
  for (const [id, guests] of store.guests) {
    if (!store.lobbies.has(id)) {
      store.guests.delete(id);
      continue;
    }
    for (const [peerId, guest] of guests) {
      if (!Number.isFinite(guest.expires_at) || guest.expires_at <= now) guests.delete(peerId);
    }
  }
}

function guestList(store, lobbyId, now) {
  const guests = store.guests.get(lobbyId);
  if (!guests) return [];
  const out = [];
  for (const [peer_id, guest] of guests) {
    if (guest.expires_at <= now) { guests.delete(peer_id); continue; }
    out.push({ peer_id, candidates: guest.candidates });
  }
  return out;
}

function publicLobby(record) {
  return {
    lobby_id: record.lobby_id,
    lobby_name: record.lobby_name,
    host_name: record.host_name,
    player_count: record.player_count,
    max_players: record.max_players,
    scale_mode: record.scale_mode,
    version: record.version,
    listed: record.listed,
    last_heartbeat: record.last_heartbeat,
    address: record.address,
    candidates: record.candidates,
  };
}

function json(status, body) {
  return { status, body };
}

export function handleRequest(store, method, pathWithQuery, bodyText = '', now = Date.now()) {
  prune(store, now);
  let url;
  try {
    url = new URL(pathWithQuery || '/', 'http://lobby.local');
  } catch {
    return json(400, { ok: false, error: 'invalid URL' });
  }
  const path = url.pathname;
  if (method === 'OPTIONS') return { status: 204, body: null };
  if (method === 'GET' && (path === '/health' || path === '/')) {
    return json(200, { ok: true, service: 'scale-lobby-broker', version: 1, lobbies: store.lobbies.size });
  }
  if (method === 'GET' && path === '/v1/lobbies') {
    const query = (url.searchParams.get('q') || '').trim().toLowerCase().slice(0, 64);
    const lobbies = [];
    for (const record of store.lobbies.values()) {
      if (!record.listed) continue;
      if (query &&
          !record.lobby_name.toLowerCase().includes(query) &&
          !record.host_name.toLowerCase().includes(query)) continue;
      lobbies.push(publicLobby(record));
      if (lobbies.length >= 64) break;
    }
    lobbies.sort((a, b) => a.lobby_name.localeCompare(b.lobby_name) || a.lobby_id.localeCompare(b.lobby_id));
    return json(200, { ok: true, lobbies });
  }
  if (method !== 'POST') return json(404, { ok: false, error: 'not found' });
  if (bodyText.length > MAX_BODY_BYTES) return json(413, { ok: false, error: 'body too large' });
  let body;
  try {
    body = bodyText ? JSON.parse(bodyText) : {};
  } catch {
    return json(400, { ok: false, error: 'invalid JSON' });
  }
  if (!body || typeof body !== 'object' || Array.isArray(body)) return json(400, { ok: false, error: 'JSON object required' });

  if (path === '/v1/register') {
    const checked = validateLobby(body);
    if (checked.error) return json(400, { ok: false, error: checked.error });
    const record = checked.record;
    store.lobbies.set(record.lobby_id, { ...record, expires_at: now + LOBBY_TTL_MS });
    return json(200, { ok: true, lobby_id: record.lobby_id, guests: guestList(store, record.lobby_id, now) });
  }
  if (path === '/v1/heartbeat') {
    const lobbyId = cleanString(body.lobby_id, 64);
    if (!lobbyId) return json(400, { ok: false, error: 'invalid lobby_id' });
    const record = store.lobbies.get(lobbyId);
    if (!record) return json(404, { ok: false, error: 'lobby not registered' });
    if (body.last_heartbeat !== undefined) {
      if (typeof body.last_heartbeat !== 'number' || !Number.isFinite(body.last_heartbeat) || body.last_heartbeat < 0)
        return json(400, { ok: false, error: 'invalid last_heartbeat' });
      record.last_heartbeat = body.last_heartbeat;
    }
    if (body.player_count !== undefined) {
      const count = cleanCount(body.player_count);
      if (count === null) return json(400, { ok: false, error: 'invalid player_count' });
      record.player_count = Math.min(count, record.max_players);
    }
    if (body.listed !== undefined) {
      if (typeof body.listed !== 'boolean') return json(400, { ok: false, error: 'invalid listed' });
      record.listed = body.listed;
    }
    if (body.lobby_name !== undefined) {
      const name = cleanString(body.lobby_name, 64);
      if (!name) return json(400, { ok: false, error: 'invalid lobby_name' });
      record.lobby_name = name;
    }
    record.expires_at = now + LOBBY_TTL_MS;
    return json(200, { ok: true, guests: guestList(store, lobbyId, now) });
  }
  if (path === '/v1/unregister') {
    const lobbyId = cleanString(body.lobby_id, 64);
    if (!lobbyId) return json(400, { ok: false, error: 'invalid lobby_id' });
    store.lobbies.delete(lobbyId);
    store.guests.delete(lobbyId);
    return json(200, { ok: true });
  }
  if (path === '/v1/candidates') {
    const lobbyId = cleanString(body.lobby_id, 64);
    if (!lobbyId) return json(400, { ok: false, error: 'invalid lobby_id' });
    const record = store.lobbies.get(lobbyId);
    if (!record) return json(404, { ok: false, error: 'lobby not found' });
    if (body.role !== 'host' && body.role !== 'guest') return json(400, { ok: false, error: 'invalid role' });
    const candidates = cleanCandidates(body.candidates);
    if (candidates === null) return json(400, { ok: false, error: 'invalid candidates' });
    if (body.role === 'host') {
      if (candidates.length) {
        record.candidates = candidates;
        record.address = candidates[0];
      }
      record.expires_at = now + LOBBY_TTL_MS;
    } else {
      const peerId = cleanString(body.peer_id, 64);
      if (!peerId) return json(400, { ok: false, error: 'invalid peer_id' });
      if (!candidates.length) return json(400, { ok: false, error: 'guest candidates required' });
      let guests = store.guests.get(lobbyId);
      if (!guests) { guests = new Map(); store.guests.set(lobbyId, guests); }
      if (!guests.has(peerId) && guests.size >= 32) return json(429, { ok: false, error: 'too many guests' });
      guests.set(peerId, { candidates, expires_at: now + GUEST_TTL_MS });
    }
    return json(200, {
      ok: true,
      host: record.candidates,
      guests: guestList(store, lobbyId, now).filter(g => g.peer_id !== cleanString(body.peer_id, 64)),
    });
  }
  return json(404, { ok: false, error: 'not found' });
}

export const CORS_HEADERS = {
  'access-control-allow-origin': '*',
  'access-control-allow-methods': 'GET, POST, OPTIONS',
  'access-control-allow-headers': 'content-type, accept',
  'cache-control': 'no-store',
};
