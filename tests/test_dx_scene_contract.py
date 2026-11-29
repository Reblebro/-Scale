"""Checks the portable camera-to-draw packet bridge and native submission hooks."""
import pathlib,subprocess,tempfile,unittest
R=pathlib.Path(__file__).resolve().parents[1]
class DxSceneContract(unittest.TestCase):
    def test_native_backends_consume_same_visibility_packet_list(self):
        cpp=(R/'src/dx-native.cpp').read_text()
        self.assertEqual(cpp.count('dxscene::collect(dxscene::previewScene(),currentView,'),2)
        self.assertIn('context->DrawIndexed(packet.indexCount,packet.firstIndex,0)',cpp)
        self.assertIn('commands->DrawIndexedInstanced(packet.indexCount,1,packet.firstIndex,0,0)',cpp)
        self.assertIn('dxscene::previewScene().mesh',cpp)
    def test_cpu_diagnostics_exposed_to_both_platforms(self):
        cpp=(R/'src/dx-native.cpp').read_text()
        self.assertLess(cpp.index('int reportScene(std::ostream& log)'),cpp.index('#ifndef _WIN32'))
        main=(R/'src/main.cpp').read_text()
        self.assertIn('return dxnative::reportScene(std::cout);',main)
    def test_packet_and_culling_smoke(self):
        with tempfile.TemporaryDirectory(prefix='scale-dx-packets-') as td:
            binary=pathlib.Path(td)/'smoke'
            subprocess.run(['g++','-std=c++20','-O1','-Wall','-Wextra','-Wpedantic',
                            str(R/'tests/dx-scene-smoke.cpp'),'-o',str(binary)],
                           check=True,timeout=45,capture_output=True,text=True)
            result=subprocess.run([str(binary)],check=True,timeout=5,capture_output=True,text=True)
            self.assertIn('PASS DirectX scene packet ranges',result.stdout)
    @unittest.skipUnless((R/'scale-frontier').exists(),'native Linux game binary unavailable')
    def test_game_provides_assetless_scene_report(self):
        result=subprocess.run([str(R/'scale-frontier'),'--dx-scene-report'],capture_output=True,text=True,timeout=15)
        self.assertEqual(result.returncode,0,result.stderr+result.stdout)
        self.assertIn('DirectX shared scene: 8 draw packets',result.stdout)
        self.assertIn('Camera t=0',result.stdout)
        # This scene contains distant objects deliberately outside the sampled frustum.
        import re
        culled=[int(n) for n in re.findall(r'(\d+) culled,',result.stdout)]
        self.assertEqual(len(culled),3)
        self.assertTrue(all(n>=1 for n in culled),result.stdout)
        self.assertIn(2,culled)
if __name__=='__main__':unittest.main()
