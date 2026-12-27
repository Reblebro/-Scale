#!/usr/bin/env node
// Local loopback signaling broker for tests and manual NAT/hole-punch checks.
// Usage: node tools/lobby-broker/mock-broker.mjs [--port 8787]
import http from 'node:http';
import { pathToFileURL } from 'node:url';
import { CORS_HEADERS, createStore, handleRequest, MAX_BODY_BYTES } from './broker-core.js';

const args = process.argv.slice(2);
let port = Number(process.env.PORT || 8787);
for (let i = 0; i < args.length; i++) {
  if (args[i] === '--port' && args[i + 1]) port = Number(args[++i]);
}
if (!Number.isInteger(port) || port < 1 || port > 65535) {
  console.error('invalid port');
  process.exit(2);
}

const store = createStore();
export function createMockServer() {
  return http.createServer((req, res) => {
    const chunks = [];
    let total = 0;
    let tooBig = false;
    req.on('data', chunk => {
      total += chunk.length;
      if (total > MAX_BODY_BYTES) { tooBig = true; return; }
      chunks.push(chunk);
    });
    req.on('end', () => {
      if (tooBig) {
        res.writeHead(413, { 'content-type': 'application/json', ...CORS_HEADERS });
        res.end(JSON.stringify({ ok: false, error: 'body too large' }));
        return;
      }
      const body = Buffer.concat(chunks).toString('utf8');
      const result = handleRequest(store, req.method, req.url, body, Date.now());
      if (result.status === 204) {
        res.writeHead(204, CORS_HEADERS);
        res.end();
        return;
      }
      res.writeHead(result.status, { 'content-type': 'application/json; charset=utf-8', ...CORS_HEADERS });
      res.end(JSON.stringify(result.body));
    });
  });
}

if (process.argv[1] && import.meta.url === pathToFileURL(process.argv[1]).href) {
  const server = createMockServer();
  server.listen(port, '127.0.0.1', () => {
    console.log(`scale-lobby-broker mock listening on http://127.0.0.1:${port}`);
  });
  const shutdown = () => server.close(() => process.exit(0));
  process.on('SIGINT', shutdown);
  process.on('SIGTERM', shutdown);
}
