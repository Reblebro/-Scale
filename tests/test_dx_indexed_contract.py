"""CPU tests cover geometry semantics; source checks never substitute for Windows GPU execution."""
import pathlib, subprocess, tempfile, unittest
R=pathlib.Path(__file__).resolve().parents[1]
class DirectXIndexingContract(unittest.TestCase):
    @classmethod
    def setUpClass(cls):
        cls.cpp=(R/'src/dx-native.cpp').read_text()
        cls.h=(R/'src/dx-geometry-bridge.hpp').read_text()
    def test_shared_mesh_packet_and_native_index_draw(self):
        for term in ('dxscene::previewScene().mesh', 'DXGI_FORMAT_R32_UINT',
                     'IASetIndexBuffer(', 'DrawIndexed(', 'DrawIndexedInstanced(',
                     'D3D11_BIND_INDEX_BUFFER','D3D12_INDEX_BUFFER_VIEW', 'IASetIndexBuffer(&ibView)'):
            self.assertIn(term,self.cpp)
    def test_dx12_gpu_local_upload_and_barrier(self):
        for term in ('D3D12_HEAP_TYPE_DEFAULT','D3D12_HEAP_TYPE_UPLOAD',
                     'D3D12_RESOURCE_STATE_COPY_DEST','CopyBufferRegion(',
                     'D3D12_RESOURCE_STATE_INDEX_BUFFER','D3D12_RESOURCE_STATE_VERTEX_AND_CONSTANT_BUFFER',
                     'await(submitted)', 'DX12 upload completion fence Signal'):
            self.assertIn(term,self.cpp)
        self.assertLess(self.cpp.index('await(submitted)'),self.cpp.index('vbView.BufferLocation='))
    def test_cpu_round_trip_welds_only_exact_vertices(self):
        exe=tempfile.mktemp(prefix='scale-dx-indexed-',suffix='.bin')
        try:
            subprocess.run(['g++','-std=c++20','-O1','-Wall','-Wextra','-pedantic',
                str(R/'tests/dx-indexed-geometry-smoke.cpp'),'-o',exe],check=True,timeout=45,
                capture_output=True,text=True)
            out=subprocess.run([exe],check=True,timeout=8,capture_output=True,text=True)
            self.assertIn('PASS DX11/DX12 indexed mesh',out.stdout)
        finally:
            pathlib.Path(exe).unlink(missing_ok=True)
if __name__=='__main__':unittest.main()
