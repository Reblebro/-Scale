"""Live-release discovery must be platform compatible and stable-safe."""
import unittest
import tempfile
from pathlib import Path
from unittest.mock import patch
from updater import scale_update as u
from tests.test_updater import fake_game, make_asset

class CompatibleReleaseDiscovery(unittest.TestCase):
    def setUp(self):
        self.tmp=tempfile.TemporaryDirectory(prefix="scale-release-fallback-")
        self.root=Path(self.tmp.name)
        fake_game(self.root)
        self.archive=self.root/"release.zip"
    def tearDown(self):
        self.tmp.cleanup()

    def test_newest_stable_windows_only_cannot_hide_linux_release(self):
        linux,asset=make_asset(self.archive,tag="v0.7.22")
        win_latest={"tag_name":"v0.7.23","prerelease":False,"draft":False,"assets":[{
            "name":"Scale-v0.7.23-Windows-x64-update.zip","state":"uploaded",
            "size":200,"digest":"sha256:"+"0"*64,
            "browser_download_url":"https://github.com/Reblebro/-Scale/releases/download/v0.7.23/Scale-v0.7.23-Windows-x64-update.zip"}]}
        calls=[]
        def catalog():
            calls.append("catalog")
            return [dict(linux,prerelease=True,tag_name="v0.9.0"),
                    win_latest,linux]
        result=u.update(self.root,"linux",get=lambda:win_latest,
                        get_catalog=catalog,
                        fetch=lambda _asset,path:path.write_bytes(self.archive.read_bytes()),
                        force=True)
        self.assertEqual(result,"staged v0.7.22")
        self.assertEqual(calls,["catalog"])
        self.assertEqual((u.state(self.root)/"pending.txt").read_text().strip(),"v0.7.22")

    def test_stable_fallback_never_promotes_prerelease(self):
        latest={"tag_name":"v0.7.24","prerelease":False,"draft":False,"assets":[]}
        preview={"tag_name":"v0.9.1","prerelease":True,"draft":False,"assets":[]}
        self.assertEqual(u.update(self.root,"linux",get=lambda:latest,
                                  get_catalog=lambda:[preview],force=True),"no-compatible-asset")

    def test_no_second_request_when_latest_is_compatible(self):
        latest,_=make_asset(self.archive,tag="v0.7.25")
        def forbidden():
            raise AssertionError("compatible /latest must not fetch whole catalog")
        result=u.update(self.root,"linux",get=lambda:latest,
                        get_catalog=forbidden,
                        fetch=lambda _asset,path:path.write_bytes(self.archive.read_bytes()),
                        force=True)
        self.assertEqual(result,"staged v0.7.25")

    def test_normal_restart_and_menu_check_ttls_are_short_but_bounded(self):
        self.assertLessEqual(u.CHECK_INTERVAL,60)
        self.assertLessEqual(u.MENU_CHECK_INTERVAL,120)
        self.assertGreaterEqual(u.CHECK_INTERVAL,30)
        self.assertLess(u.PREVIEW_CHECK_INTERVAL,u.CHECK_INTERVAL)

if __name__=="__main__":
    unittest.main()
