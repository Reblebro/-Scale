"""Stable Steam installer handles staggered Linux/Windows assets."""
import io
import json
import unittest
from unittest import mock
import steam_installer as installer


def release(tag, osname, *, preview=False, full=True):
    name=f"Scale-{tag}-{osname}-x64"+("" if full else "-update")+".zip"
    return {"tag_name":tag, "draft":False, "prerelease":preview, "assets":[{
        "name":name,"state":"uploaded","size":1024,
        "digest":"sha256:"+"a"*64,
        "browser_download_url":
            f"https://github.com/Reblebro/-Scale/releases/download/{tag}/{name}"
    }]}


class SteamStableDiscovery(unittest.TestCase):
    def setup_responses(self, latest, catalog):
        calls=[]
        def fake(request, *, timeout):
            url=request.full_url
            calls.append(url)
            payload=latest if url==installer.API else catalog
            return io.BytesIO(json.dumps(payload).encode())
        return calls, fake

    def test_cross_platform_latest_falls_back_to_latest_stable_full_zip(self):
        latest=release("v0.8.26","Windows")
        selected=release("v0.8.25","Linux")
        calls, fake=self.setup_responses(latest,[
            release("v0.8.27","Linux",preview=True),
            selected,release("v0.8.24","Linux"),
            release("v0.8.23","Linux",full=False),
        ])
        with mock.patch.object(installer.urllib.request,"urlopen",side_effect=fake):
            found,asset=installer.fetch_release("Linux")
        self.assertEqual(found["tag_name"],"v0.8.25")
        self.assertIn("Linux-x64.zip",asset["name"])
        self.assertEqual(calls,[installer.API,installer.CATALOG_API])

    def test_latest_correct_os_avoids_catalog_request(self):
        latest=release("v0.8.28","Windows")
        calls,fake=self.setup_responses(latest,[])
        with mock.patch.object(installer.urllib.request,"urlopen",side_effect=fake):
            found,_=installer.fetch_release("Windows")
        self.assertEqual(found["tag_name"],"v0.8.28")
        self.assertEqual(calls,[installer.API])

    def test_stable_never_inherits_preview_or_delta(self):
        latest=release("v0.8.26","Linux")
        calls,fake=self.setup_responses(latest,[
            release("v0.8.27","Windows",preview=True),
            release("v0.8.26","Windows",full=False),
        ])
        with mock.patch.object(installer.urllib.request,"urlopen",side_effect=fake):
            with self.assertRaisesRegex(installer.InstallError,"No complete stable"):
                installer.fetch_release("Windows")

if __name__=="__main__":
    unittest.main()
