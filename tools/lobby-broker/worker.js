// Cloudflare Worker signaling broker for !Scale zero-config co-op lobbies.
// Deploy with `wrangler deploy` (see README.md). A single Durable Object owns
// lobby + guest candidate state so every region observes one consistent list.
import {
  CORS_HEADERS, createStore, handleRequest, hydrateStore, serializeStore,
} from './broker-core.js';

export class LobbyStore {
  constructor(state, env) {
    this.state = state;
    this.env = env;
    this.store = createStore();
    this.ready = this.state.blockConcurrencyWhile(async () => {
      const saved = await this.state.storage.get('store');
      if (saved) this.store = hydrateStore(saved);
    });
  }

  async fetch(request) {
    await this.ready;
    const url = new URL(request.url);
    let bodyText = '';
    if (request.method === 'POST') {
      bodyText = await request.text();
      if (bodyText.length > 8192) {
        return new Response(JSON.stringify({ ok: false, error: 'body too large' }), {
          status: 413, headers: { 'content-type': 'application/json', ...CORS_HEADERS },
        });
      }
    }
    const result = handleRequest(this.store, request.method, url.pathname + url.search, bodyText, Date.now());
    if (request.method === 'POST') {
      await this.state.storage.put('store', serializeStore(this.store));
    }
    if (result.status === 204) return new Response(null, { status: 204, headers: CORS_HEADERS });
    return new Response(JSON.stringify(result.body), {
      status: result.status,
      headers: { 'content-type': 'application/json; charset=utf-8', ...CORS_HEADERS },
    });
  }
}

export default {
  async fetch(request, env) {
    if (request.method === 'OPTIONS') return new Response(null, { status: 204, headers: CORS_HEADERS });
    if (!env || !env.LOBBY_STORE) {
      return new Response(JSON.stringify({ ok: false, error: 'LOBBY_STORE binding missing' }), {
        status: 500, headers: { 'content-type': 'application/json', ...CORS_HEADERS },
      });
    }
    const id = env.LOBBY_STORE.idFromName('global');
    return env.LOBBY_STORE.get(id).fetch(request);
  },
};
