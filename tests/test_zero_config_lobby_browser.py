from pathlib import Path
import re
import unittest

ROOT = Path(__file__).resolve().parents[1]


class ZeroConfigLobbyBrowserContract(unittest.TestCase):
    def test_native_capture_validator_lists_three_browser_scenes(self):
        tool = (ROOT / "tools" / "verify_coop_captures.py").read_text()
        for scene in ("ui-browser", "ui-search", "ui-host"):
            self.assertIn(f'"{scene}"', tool)
        self.assertIn('PASS co-op lobby browser', tool)
        self.assertIn('six native captures', tool)
        self.assertIn('ui_changes("ui-browser","ui-search")', tool)
        self.assertIn('ui_changes("ui-browser","ui-host")', tool)

    def test_browser_ui_exposes_one_click_host_search_and_advanced_drawer(self):
        ui = (ROOT / "src" / "coop-ui.hpp").read_text()
        for name in ("Search", "Lobby0", "Lobby1", "Lobby2", "Lobby3", "Host",
                     "Copy", "Discord", "LobbyName", "Listed", "Leave",
                     "Advanced", "Close", "Endpoint", "Direct", "Scan",
                     "Discovered", "JoinLan", "JoinIp", "KeyFile", "LoadKey",
                     "Mode", "Device", "Loopback", "Proximity", "Radio", "Pitch"):
            self.assertIn(name, ui)
        for helper in ("isAdvanced", "isLobbyRow", "lobbyIndex", "stepVisible"):
            self.assertRegex(ui, rf"inline\s+\w+\s+{helper}\(")
        self.assertIn("at(24,56,628,38)", ui)       # search bar
        self.assertIn("at(676,88,330,36)", ui)      # advanced endpoint IP:port

    def test_default_urls_and_overrides_are_documented_in_sources(self):
        signaling = (ROOT / "src" / "lobby-signaling.cpp").read_text()
        browser = (ROOT / "src" / "lobby-browser.cpp").read_text()
        coop = (ROOT / "src" / "game-coop.cpp").read_text()
        lobby = (ROOT / "src" / "net-lobby.cpp").read_text()
        self.assertIn("https://scale-lobby-broker.workers.dev", coop + signaling + browser)
        self.assertIn("SCALE_LOBBY_BROKER", coop + browser + signaling)
        self.assertIn("stun.cloudflare.com:3478", lobby + coop + browser + signaling)
        self.assertIn("SCALE_STUN_SERVER", lobby + coop + browser + signaling)

    def test_worker_route_documentation_matches_sources(self):
        readme = (ROOT / "tools" / "lobby-broker" / "README.md").read_text()
        for route in ("GET /health", "POST /v1/register", "POST /v1/heartbeat",
                      "POST /v1/candidates", "GET /v1/lobbies?q=name",
                      "POST /v1/unregister"):
            self.assertIn(route, readme)
        self.assertIn("8 KiB", readme)
        self.assertIn("12 IPv4", readme)

    def test_branch_ci_triggers_include_zero_config_branch(self):
        workflow = (ROOT / ".github" / "workflows" / "leviathan-desktop-preview.yml").read_text()
        quest = (ROOT / ".github" / "workflows" / "quest2-lab.yml").read_text()
        self.assertIn("opencode/zero-config-lobby-browser", workflow)
        self.assertIn("opencode/zero-config-lobby-browser", quest)


if __name__ == "__main__":
    unittest.main()
