import contextlib
import io
import tempfile
import unittest
from pathlib import Path
from tools.verify_thin_material_ab import verify


class ThinMaterialEvidenceTests(unittest.TestCase):
    def test_rejects_missing_or_changed_capture(self):
        with tempfile.TemporaryDirectory() as directory:
            root=Path(directory)
            before=b'P6\n640 420\n255\n'+bytes(range(256))*3150
            # 256*3150 = 806400 bytes, exactly 640*420*3.
            after=before[:-60]+bytes(60)
            for side,data in (('before',before),('after',after)):
                (root/side).mkdir()
                for scene in ('canopy','fern','amber','sap'):
                    (root/side/f'{scene}.dxreplay').write_bytes(b'x'*40)
                    for suffix in ('','-WARP'):
                        (root/side/f'{scene}{suffix}.ppm').write_bytes(data)
            with contextlib.redirect_stdout(io.StringIO()):
                verify(root)  # synthetic unit fixture only, never native evidence
            self.assertTrue((root/'material-metrics.json').is_file())
            (root/'after'/'sap-WARP.ppm').write_bytes(before)
            with self.assertRaisesRegex(ValueError,'No measurable'):
                verify(root)
            (root/'after'/'sap-WARP.ppm').write_bytes(after)
            (root/'after'/'sap.dxreplay').write_bytes(b'y'*40)
            with self.assertRaisesRegex(ValueError,'Changed geometry'):
                verify(root)
