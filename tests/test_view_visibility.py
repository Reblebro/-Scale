"""Portable guardrails for CPU frustum culling and subtle witness eye lighting."""
import pathlib
import subprocess
import tempfile
import unittest

ROOT = pathlib.Path(__file__).resolve().parents[1]

class VisibilityAndEyeContract(unittest.TestCase):
    def test_portable_visibility_and_iris_profile(self):
        with tempfile.TemporaryDirectory(prefix='scale-visibility-') as tmp:
            binary = pathlib.Path(tmp) / 'visibility-smoke'
            subprocess.run(['g++', '-std=c++20', '-O1', '-Wall', '-Wextra', '-Wpedantic',
                            str(ROOT/'tests/view-visibility-smoke.cpp'), '-o', str(binary)],
                           check=True, capture_output=True, text=True, timeout=35)
            output = subprocess.run([str(binary)], check=True, capture_output=True,
                                    text=True, timeout=10)
            self.assertIn('PASS conservative view culling', output.stdout)

    def test_color_pass_only_and_animated_body_short_circuit(self):
        renderer = (ROOT/'src/render.cpp').read_text()
        source = (ROOT/'src/game-expedition.cpp').read_text()
        self.assertIn('if(!cut && width_>0 && height_>0 && mesh.localSphere.valid', renderer)
        self.assertIn('viewvisibility::visible', renderer)
        # Each upload overload now has two exclusive backends. The packet-only
        # path must update the same conservative bounds without a GL upload.
        plain = renderer[renderer.index('void Mesh::upload(const Geometry&'):
                         renderer.index('void Mesh::uploadIndexed(')]
        indexed_start = renderer.index('void Mesh::uploadIndexed(')
        indexed = renderer[indexed_start:renderer.index('namespace {', indexed_start)]
        for upload in (plain, indexed):
            branch = upload.index('if(renderpacket::RetainGeometry::packetOnly())')
            finish = upload.index('return;', upload.index('localSphere=meshBounds(data.points)', branch))
            packet = upload[branch:finish]
            native_gl = upload[finish:]
            self.assertEqual(packet.count('localSphere=meshBounds(data.points)'), 1)
            self.assertEqual(native_gl.count('localSphere=meshBounds(data.points)'), 1)
            self.assertIn('packetGeometry=std::make_shared', packet)
            self.assertNotIn('glBufferData(', packet)
            self.assertIn('glBufferData(', native_gl)
        self.assertIn('return viewvisibility::enclose(points);', renderer)
        start = source.index('void Game::drawWitness(const View& view)')
        end = source.index('double Game::witnessHit(', start)
        witness = source[start:end]
        self.assertLess(witness.index('if(!view.sees('), witness.index('witnessBody.upload(true)'))
        self.assertIn('witnesseye::emissive', witness)
        # The shadow pass must remain independent of the view-culled color pass.
        scene = (ROOT/'src/game.cpp').read_text()
        self.assertIn('renderer.shadowCreature', scene)

if __name__ == '__main__':
    unittest.main()
