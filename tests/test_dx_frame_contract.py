"""Structure checks for unexecuted Windows GPU branches, not GPU validation."""
import pathlib
import unittest

ROOT=pathlib.Path(__file__).resolve().parents[1]
class DxFrameContract(unittest.TestCase):
    @classmethod
    def setUpClass(cls):
        cls.source=(ROOT/'src/dx-native.cpp').read_text()
        cls.frame=(ROOT/'src/dx-frame.hpp').read_text()
    def test_single_hlsl_frame_contract_used_by_both_apis(self):
        for term in ('cbuffer SceneFrame : register(b0)',
                     'row_major float4x4 viewProjection',
                     'mul(float4(input.position,1.0),viewProjection)',
                     'float3 world : TEXCOORD2',
                     'float3 normal : TEXCOORD3',
                     'float fogDistance=length(input.world-cameraAndTime.xyz)'):
            self.assertIn(term,self.source)
        self.assertIn('dxframe::fromView(',self.source)
        self.assertIn('dxframe::previewView(elapsedSeconds)',self.source)
    def test_constant_buffers_not_confused_with_vertex_buffers(self):
        self.assertIn('D3D11_BIND_CONSTANT_BUFFER',self.source)
        self.assertIn('D3D11_MAP_WRITE_DISCARD',self.source)
        self.assertIn('VSSetConstantBuffers(',self.source)
        self.assertIn('PSSetConstantBuffers(',self.source)
        self.assertIn('D3D12_ROOT_PARAMETER_TYPE_CBV',self.source)
        self.assertIn('SetGraphicsRootConstantBufferView(0,frameConstants[current]->GetGPUVirtualAddress())',self.source)
    def test_gpu_fence_precedes_dx12_cb_rewrite(self):
        fn=self.source.split('struct Dx12 final',1)[1].split('void frame(float elapsedSeconds)override{',1)[1]
        self.assertLess(fn.index('await(inflight[current])'),fn.index('std::memcpy(mappedFrame[current]'))
        self.assertLess(fn.index('std::memcpy(mappedFrame[current]'),fn.index('SetGraphicsRootConstantBufferView('))
        self.assertIn('for(UINT i=0;i<kBufferCount;++i)',self.source)
        self.assertIn('frameConstants[kBufferCount]',self.source)
    def test_view_matches_existing_gl_fov_convention(self):
        for x in ('#include "render.hpp"','float fovScale','fovScale/aspect','row-vector',
                  'view.fov','sizeof(FrameConstants)==256'):
            self.assertIn(x,self.frame)
        self.assertIn('float(view.near),float(view.far)',self.frame)
    def test_frame_and_depth_can_be_resized(self):
        self.assertIn('surface->resize(unsigned(w),unsigned(h))',self.source)
        self.assertIn('state.size.width,state.size.height,elapsedSeconds',self.source)
        self.assertIn('state.resized({w,h})',self.source)
    def test_preview_is_not_mislabeled_as_complete_scene(self):
        self.assertIn('This is NOT the full game world renderer',self.source)
if __name__=='__main__': unittest.main()
