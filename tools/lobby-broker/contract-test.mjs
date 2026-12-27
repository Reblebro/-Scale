#!/usr/bin/env node
// Contract test for the shared lobby signaling broker core used by both the
// Cloudflare Worker Durable Object and the local loopback mock broker.
import assert from 'node:assert/strict';
import {
  CORS_HEADERS, GUEST_TTL_MS, LOBBY_TTL_MS, MAX_BODY_BYTES, MAX_CANDIDATES,
  REQUIRED_FIELDS, createStore, handleRequest, hydrateStore, serializeStore, validAddress,
} from './broker-core.js';

assert.equal(LOBBY_TTL_MS, 20000);
assert.equal(GUEST_TTL_MS, 20000);
assert.equal(MAX_BODY_BYTES, 8192);
assert.equal(MAX_CANDIDATES, 12);
for (const field of ['lobby_id', 'lobby_name', 'host_name', 'player_count', 'max_players',
  'scale_mode', 'version', 'listed', 'last_heartbeat']) {
  assert.ok(REQUIRED_FIELDS.includes(field), field);
}
assert.equal(CORS_HEADERS['access-control-allow-origin'], '*');

assert.ok(validAddress('203.0.113.7:34567'));
assert.ok(validAddress('192.168.1.9:1'));
assert.ok(validAddress('10.0.0.1:65535'));
for (const bad of ['0.0.0.0:0', '256.1.1.1:44', '1.2.3.4', '1.2.3.4:65536', 'host:44',
  '1.2.3.4:44\n', '::1:44', '', null, 42]) {
  assert.equal(validAddress(bad), false, String(bad));
}

const base = {
  lobby_id: 'axl-lobby', lobby_name: "Axl's World", host_name: 'Axl',
  player_count: 1, max_players: 4, scale_mode: 'coop', version: '0.8.28',
  listed: true, last_heartbeat: 1234,
  address: '203.0.113.7:34567',
  candidates: ['203.0.113.7:34567', '192.168.1.9:34567', 'bad', '203.0.113.7:34567'],
};
const store = createStore();
let now = 1000;

// Health and required route behavior.
let res = handleRequest(store, 'GET', '/health', '', now);
assert.equal(res.status, 200);
assert.equal(res.body.ok, true);
assert.equal(res.body.service, 'scale-lobby-broker');
res = handleRequest(store, 'OPTIONS', '/v1/lobbies', '', now);
assert.equal(res.status, 204);
assert.equal(res.body, null);

// Registration requires every snake_case contract field.
for (const field of REQUIRED_FIELDS) {
  const missing = { ...base };
  delete missing[field];
  res = handleRequest(store, 'POST', '/v1/register', JSON.stringify(missing), now);
  assert.equal(res.status, 400, `missing ${field}`);
  assert.match(res.body.error, /missing required field/);
}
// Invalid values and oversize bodies are rejected before state changes.
for (const patch of [
  { lobby_id: '' }, { lobby_name: '   ' }, { host_name: '' }, { listed: 'yes' },
  { player_count: 0 }, { player_count: 5 }, { max_players: 0 }, { last_heartbeat: -1 },
  { address: 'bad' }, { address: '', candidates: [] }, { candidates: '203.0.113.7:34567' },
]) {
  res = handleRequest(store, 'POST', '/v1/register', JSON.stringify({ ...base, ...patch }), now);
  assert.equal(res.status, 400, JSON.stringify(patch));
}
res = handleRequest(store, 'POST', '/v1/register', JSON.stringify(base), 1000);
assert.equal(res.status, 200);
assert.equal(res.body.ok, true);
assert.deepEqual(res.body.guests, []);
res = handleRequest(store, 'POST', '/v1/register', ' '.repeat(MAX_BODY_BYTES + 1), now);
assert.equal(res.status, 413);
res = handleRequest(store, 'POST', '/v1/register', 'not json', now);
assert.equal(res.status, 400);
res = handleRequest(store, 'POST', '/v1/register', '[]', now);
assert.equal(res.status, 400);

// Register a second lobby, one hidden from the browser and one matching Fin.
res = handleRequest(store, 'POST', '/v1/register', JSON.stringify({
  ...base, lobby_id: 'fin-lobby', lobby_name: "Fin's Bay", host_name: 'Fin',
  address: '198.51.100.4:34568', candidates: ['198.51.100.4:34568'],
}), now);
assert.equal(res.status, 200);
res = handleRequest(store, 'POST', '/v1/register', JSON.stringify({
  ...base, lobby_id: 'private-lobby', lobby_name: 'Secret Lab', host_name: 'Axl',
  listed: false, address: '198.51.100.9:34569', candidates: ['198.51.100.9:34569'],
}), now);
assert.equal(res.status, 200);

// Browser list is listed-only, searchable by lobby name and host name.
res = handleRequest(store, 'GET', '/v1/lobbies', '', now);
assert.equal(res.status, 200);
assert.equal(res.body.lobbies.length, 2);
assert.deepEqual(res.body.lobbies.map(l => l.lobby_id), ['axl-lobby', 'fin-lobby']);
assert.deepEqual(res.body.lobbies[0].candidates, ['203.0.113.7:34567', '192.168.1.9:34567']);
res = handleRequest(store, 'GET', '/v1/lobbies?q=axl', '', now);
assert.deepEqual(res.body.lobbies.map(l => l.lobby_id), ['axl-lobby']);
res = handleRequest(store, 'GET', '/v1/lobbies?q=FIN', '', now);
assert.deepEqual(res.body.lobbies.map(l => l.lobby_id), ['fin-lobby']);
res = handleRequest(store, 'GET', '/v1/lobbies?q=zzz', '', now);
assert.deepEqual(res.body.lobbies, []);
res = handleRequest(store, 'GET', '/v1/lobbies?q=Secret', '', now);
assert.deepEqual(res.body.lobbies, []);

// Guest publishes NAT punch candidates; host sees guests, guest sees host and
// other guests but not itself.
res = handleRequest(store, 'POST', '/v1/candidates', JSON.stringify({
  lobby_id: 'axl-lobby', role: 'guest', peer_id: 'guest-1',
  candidates: ['203.0.113.7:45678', 'bad', '203.0.113.7:45678'],
}), now);
assert.equal(res.status, 200);
assert.deepEqual(res.body.host, ['203.0.113.7:34567', '192.168.1.9:34567']);
assert.deepEqual(res.body.guests, []);
res = handleRequest(store, 'POST', '/v1/candidates', JSON.stringify({
  lobby_id: 'axl-lobby', role: 'host',
  candidates: ['203.0.113.7:34567', '192.168.1.9:34570'],
}), now);
assert.equal(res.status, 200);
assert.deepEqual(res.body.host, ['203.0.113.7:34567', '192.168.1.9:34570']);
assert.deepEqual(res.body.guests, [{ peer_id: 'guest-1', candidates: ['203.0.113.7:45678'] }]);
res = handleRequest(store, 'POST', '/v1/candidates', JSON.stringify({
  lobby_id: 'axl-lobby', role: 'guest', peer_id: 'guest-1',
  candidates: ['203.0.113.7:45678'],
}), now);
assert.deepEqual(res.body.guests, []);
for (const patch of [
  { role: 'other' }, { role: 'guest', peer_id: '' },
  { role: 'guest', peer_id: 'g', candidates: [] },
  { role: 'host', candidates: 'bad' },
]) {
  res = handleRequest(store, 'POST', '/v1/candidates', JSON.stringify({
    lobby_id: 'axl-lobby', ...patch,
  }), now);
  assert.equal(res.status, 400, JSON.stringify(patch));
}
res = handleRequest(store, 'POST', '/v1/candidates', JSON.stringify({
  lobby_id: 'missing', role: 'guest', peer_id: 'g', candidates: ['203.0.113.7:45678'],
}), now);
assert.equal(res.status, 404);

// Heartbeat refreshes TTL and metadata; unlisting removes from the browser.
res = handleRequest(store, 'POST', '/v1/heartbeat', JSON.stringify({
  lobby_id: 'axl-lobby', player_count: 3, listed: true, last_heartbeat: 2222,
  lobby_name: "Axl's New World",
}), now + 10000);
assert.equal(res.status, 200);
assert.equal(res.body.guests.length, 1);
res = handleRequest(store, 'GET', '/v1/lobbies?q=Axl', '', now + 10000);
assert.equal(res.body.lobbies.length, 1);
assert.equal(res.body.lobbies[0].lobby_name, "Axl's New World");
assert.equal(res.body.lobbies[0].player_count, 3);
assert.equal(res.body.lobbies[0].last_heartbeat, 2222);
res = handleRequest(store, 'POST', '/v1/heartbeat', JSON.stringify({
  lobby_id: 'axl-lobby', listed: false,
}), now + 10000);
assert.equal(res.status, 200);
res = handleRequest(store, 'GET', '/v1/lobbies', '', now + 10000);
assert.deepEqual(res.body.lobbies.map(l => l.lobby_id), ['fin-lobby']);
res = handleRequest(store, 'POST', '/v1/heartbeat', JSON.stringify({ lobby_id: 'missing' }), now);
assert.equal(res.status, 404);

// TTL expiry removes stale lobbies and their guest candidates.
res = handleRequest(store, 'GET', '/v1/lobbies', '', now + 10000 + LOBBY_TTL_MS + 1);
assert.equal(res.body.lobbies.length, 0);
res = handleRequest(store, 'POST', '/v1/candidates', JSON.stringify({
  lobby_id: 'axl-lobby', role: 'guest', peer_id: 'guest-1', candidates: ['203.0.113.7:45678'],
}), now + 10000 + LOBBY_TTL_MS + 2);
assert.equal(res.status, 404);

// Unregister removes lobby state; persistence round-trips through JSON.
res = handleRequest(store, 'POST', '/v1/register', JSON.stringify(base), now + 30000);
assert.equal(res.status, 200);
res = handleRequest(store, 'POST', '/v1/candidates', JSON.stringify({
  lobby_id: 'axl-lobby', role: 'guest', peer_id: 'guest-2', candidates: ['203.0.113.8:45678'],
}), now + 30000);
assert.equal(res.status, 200);
const saved = JSON.parse(JSON.stringify(serializeStore(store)));
const restored = hydrateStore(saved);
res = handleRequest(restored, 'POST', '/v1/heartbeat', JSON.stringify({ lobby_id: 'axl-lobby' }), now + 30000);
assert.equal(res.status, 200);
assert.deepEqual(res.body.guests, [{ peer_id: 'guest-2', candidates: ['203.0.113.8:45678'] }]);
res = handleRequest(restored, 'POST', '/v1/unregister', JSON.stringify({ lobby_id: 'axl-lobby' }), now + 30000);
assert.equal(res.status, 200);
res = handleRequest(restored, 'POST', '/v1/heartbeat', JSON.stringify({ lobby_id: 'axl-lobby' }), now + 30000);
assert.equal(res.status, 404);

// Candidate cap: never store more than MAX_CANDIDATES distinct addresses.
const many = Array.from({ length: 20 }, (_, i) => `10.0.0.${i + 1}:${40000 + i}`);
res = handleRequest(restored, 'POST', '/v1/register', JSON.stringify({
  ...base, lobby_id: 'cap', address: many[0], candidates: many,
}), now + 30000);
assert.equal(res.status, 200);
res = handleRequest(restored, 'GET', '/v1/lobbies?q=Axl', '', now + 30000);
assert.equal(res.body.lobbies.find(l => l.lobby_id === 'cap').candidates.length, MAX_CANDIDATES);
res = handleRequest(restored, 'POST', '/v1/unknown', '{}', now + 30000);
assert.equal(res.status, 404);
res = handleRequest(restored, 'DELETE', '/v1/lobbies', '', now + 30000);
assert.equal(res.status, 404);

console.log('PASS lobby broker contract: snake_case validation, listed search, TTL expiry, punch candidate exchange and persistence');
