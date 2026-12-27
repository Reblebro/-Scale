from pathlib import Path
import shutil
import subprocess
import unittest

ROOT = Path(__file__).resolve().parents[1]
BROKER = ROOT / "tools" / "lobby-broker"


class LobbyBrokerContract(unittest.TestCase):
    def test_deployable_worker_and_mock_share_core(self):
        core = (BROKER / "broker-core.js").read_text()
        worker = (BROKER / "worker.js").read_text()
        mock = (BROKER / "mock-broker.mjs").read_text()
        wrangler = (BROKER / "wrangler.toml").read_text()
        for route in ("/health", "/v1/register", "/v1/heartbeat", "/v1/unregister",
                      "/v1/lobbies", "/v1/candidates"):
            self.assertIn(route, core)
        self.assertIn("class LobbyStore", worker)
        self.assertIn("idFromName('global')", worker)
        self.assertIn("serializeStore", worker)
        self.assertIn("handleRequest", mock)
        self.assertIn('new_sqlite_classes = ["LobbyStore"]', wrangler)
        self.assertIn('class_name = "LobbyStore"', wrangler)
        self.assertIn("LOBBY_TTL_MS = 20000", core)
        self.assertIn("MAX_BODY_BYTES = 8192", core)
        self.assertIn("MAX_CANDIDATES = 12", core)

    def test_one_minute_deploy_guide(self):
        readme = (BROKER / "README.md").read_text()
        self.assertIn("1-minute deploy", readme)
        self.assertIn("npx wrangler deploy", readme)
        self.assertIn("SCALE_LOBBY_BROKER", readme)
        self.assertIn("stun.cloudflare.com:3478", readme)
        self.assertIn("node tools/lobby-broker/mock-broker.mjs", readme)
        self.assertIn("20 seconds", readme)

    def test_node_contract_harness(self):
        node = shutil.which("node")
        if not node:
            self.skipTest("node is not installed")
        result = subprocess.run(
            [node, str(BROKER / "contract-test.mjs")],
            cwd=ROOT, text=True, capture_output=True, timeout=60)
        self.assertEqual(result.returncode, 0, result.stdout + result.stderr)
        self.assertIn("PASS lobby broker contract:", result.stdout)

    def test_mock_broker_loopback_http(self):
        node = shutil.which("node")
        if not node:
            self.skipTest("node is not installed")
        harness = r"""
import assert from 'node:assert/strict';
import { createMockServer } from './mock-broker.mjs';
const server = createMockServer();
await new Promise(resolve => server.listen(0, '127.0.0.1', resolve));
const port = server.address().port;
const base = `http://127.0.0.1:${port}`;
const post = (path, body) => fetch(base + path, {
  method: 'POST', headers: { 'content-type': 'application/json' }, body: JSON.stringify(body),
});
const lobby = {
  lobby_id: 'interop', lobby_name: "Axl's World", host_name: 'Axl',
  player_count: 1, max_players: 4, scale_mode: 'coop', version: '0.8.28',
  listed: true, last_heartbeat: 1, address: '203.0.113.7:34567',
  candidates: ['203.0.113.7:34567'],
};
let res = await post('/v1/register', lobby);
assert.equal(res.status, 200);
assert.equal((await res.json()).ok, true);
res = await fetch(base + '/v1/lobbies?q=axl');
const list = await res.json();
assert.equal(list.lobbies.length, 1);
assert.equal(list.lobbies[0].host_name, 'Axl');
res = await post('/v1/candidates', {
  lobby_id: 'interop', role: 'guest', peer_id: 'p1', candidates: ['198.51.100.2:44444'],
});
assert.equal(res.status, 200);
assert.deepEqual((await res.json()).host, ['203.0.113.7:34567']);
res = await fetch(base + '/v1/lobbies', { method: 'OPTIONS' });
assert.equal(res.status, 204);
assert.equal(res.headers.get('access-control-allow-origin'), '*');
await new Promise(resolve => server.close(resolve));
console.log('PASS mock-broker HTTP loopback');
"""
        script = BROKER / ".loopback-test.mjs"
        try:
            script.write_text(harness)
            result = subprocess.run([node, str(script)], cwd=ROOT, text=True,
                                    capture_output=True, timeout=60)
        finally:
            script.unlink(missing_ok=True)
        self.assertEqual(result.returncode, 0, result.stdout + result.stderr)
        self.assertIn("PASS mock-broker HTTP loopback", result.stdout)


if __name__ == "__main__":
    unittest.main()
