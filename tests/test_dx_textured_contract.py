"""DX atlas and footprint smoke; does not pretend to execute native Windows code."""
import pathlib,subprocess,tempfile,unittest
R=pathlib.Path(__file__).resolve().parents[1]
class DxTexturedContract(unittest.TestCase):
    @classmethod
    def setUpClass(cls):
        cls.cpp=(R/'src/dx-native.cpp').read_text()
    def test_dx11_texture_view_and_sampler(self):
        for term in ('CreateTexture2D(&td,&texels,&texture)',
                     'CreateShaderResourceView(texture.Get()',
                     'CreateSamplerState(&sample,&sampler)',
                     'PSSetShaderResources(', 'PSSetSamplers('):
            self.assertIn(term,self.cpp)
    def test_dx12_texture_upload_and_shader_access(self):
        for term in ('GetCopyableFootprints(', 'dxupload::copyRgbaRows(',
                     'CopyTextureRegion(', 'D3D12_RESOURCE_STATE_PIXEL_SHADER_RESOURCE',
                     'D3D12_DESCRIPTOR_HEAP_FLAG_SHADER_VISIBLE',
                     'D3D12_ROOT_PARAMETER_TYPE_DESCRIPTOR_TABLE',
                     'SetGraphicsRootDescriptorTable(',
                     'D3D12_STATIC_SAMPLER_DESC',
                     'await(submitted)'):
            self.assertIn(term,self.cpp)
        self.assertLess(self.cpp.index('await(submitted)'),self.cpp.index('CreateDescriptorHeap(&srvDesc'))
    def test_both_backends_share_texture_pixel_shader(self):
        self.assertIn('Texture2D materialAtlas : register(t0);',self.cpp)
        self.assertIn('SamplerState materialSampler : register(s0);',self.cpp)
        self.assertIn('materialAtlas.Sample(materialSampler,atlasUV)',self.cpp)
        self.assertEqual(self.cpp.count('compile("PSMain","ps_5_0")'),2)
    def test_portable_texture_rgba_and_row_pitch(self):
        for src,expected in [('dx-material-atlas-smoke.cpp','PASS DX11/DX12 shared procedural preview atlas'),
                             ('dx-texture-upload-smoke.cpp','PASS padded DirectX RGBA8')]:
            with tempfile.TemporaryDirectory(prefix='scale-dx-atlas-') as dir:
                binary=pathlib.Path(dir)/'test'
                subprocess.run(['g++','-std=c++20','-O1','-Wall','-Wextra','-Wpedantic',
                                str(R/'tests'/src),'-o',str(binary)],check=True,timeout=45,capture_output=True,text=True)
                out=subprocess.run([str(binary)],check=True,timeout=8,capture_output=True,text=True)
                self.assertIn(expected,out.stdout)
if __name__=='__main__':unittest.main()
