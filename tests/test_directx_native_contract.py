"""Portable regression checks for the Windows-only native DX11/DX12 work.
These tests inspect contracts, they do not claim that GPU code ran on Linux.
"""
import pathlib
import subprocess
import tempfile
import unittest

ROOT=pathlib.Path(__file__).resolve().parents[1]
class DirectXNativeContract(unittest.TestCase):
    @classmethod
    def setUpClass(cls):
        cls.cpp=(ROOT/'src/dx-native.cpp').read_text()
        cls.main=(ROOT/'src/main.cpp').read_text()
        cls.build=(ROOT/'tools/Build-Windows.ps1').read_text()
    def test_real_devices_and_flip_model_swapchains(self):
        for api in ('D3D11CreateDevice','D3D12CreateDevice'):
            self.assertIn(api,self.cpp)
        self.assertIn('CreateSwapChainForHwnd',self.cpp)
        self.assertIn('DXGI_SWAP_EFFECT_FLIP_DISCARD',self.cpp)
        self.assertIn('ResizeBuffers',self.cpp)
    def test_native_shader_and_geometry_submission(self):
        for term in ('D3DCompile(', 'CreateVertexShader(', 'CreatePixelShader(',
                     'CreateGraphicsPipelineState(', 'CreateCommittedResource(',
                     'DrawIndexedInstanced(', 'context->DrawIndexed(', 'dxscene::previewScene().mesh'):
            self.assertIn(term,self.cpp)
    def test_hardware_adapter_failure_does_not_silently_use_warp(self):
        self.assertIn('if(software){',self.cpp)
        self.assertIn('No compatible hardware DXGI adapter',self.cpp)
        self.assertIn('--dx-warp is available',self.cpp)
        self.assertIn('supports(a.Get(),api)',self.cpp)
    def test_dx12_fences_and_resource_transitions(self):
        for term in ('D3D12_RESOURCE_STATE_PRESENT','D3D12_RESOURCE_STATE_RENDER_TARGET',
                     'CreateCommandAllocator(', 'SetEventOnCompletion(', 'WaitForSingleObject(',
                     'queue->Signal(', 'await(inflight[current])', 'flush();for(auto& target'):
            self.assertIn(term,self.cpp)
    def test_depth_buffers_and_gpu_faults(self):
        for term in ('CreateDepthStencilState(', 'CreateDepthStencilView(',
                     'D3D12_RESOURCE_FLAG_ALLOW_DEPTH_STENCIL',
                     'ClearDepthStencilView(', 'DXGI_ERROR_DEVICE_REMOVED',
                     'DXGI_ERROR_DEVICE_RESET'):
            self.assertIn(term,self.cpp)
    def test_preview_separated_from_gameplay(self):
        self.assertIn('return dxnative::runPreview(options,std::cout);',self.main)
        self.assertIn('using OpenGL 3.3 for this launch',self.main)
        self.assertIn('full game still uses OpenGL',self.main)
        self.assertIn('if(v=="--dx-warp")options.warp=true',self.main)
    def test_windows_packager_links_sdk_and_can_run_native_smoke(self):
        for term in ('dx-native', 'd3d11.lib', 'd3d12.lib', 'dxgi.lib',
                     'd3dcompiler.lib', '[switch]$RunDirectXValidation', '--dx-warp',
                     '--dx-frames 6'):
            self.assertIn(term,self.build)
    def test_pure_lifecycle_native_geometry_tests(self):
        for test in ('dx-lifecycle-smoke.cpp','dx-geometry-bridge-smoke.cpp'):
            self.assertTrue((ROOT/'tests'/test).is_file())
        self.assertIn('std::isfinite', (ROOT/'src/dx-geometry-bridge.hpp').read_text())
    def test_linux_reports_native_preview_unavailable(self):
        bin=ROOT/'scale-frontier'
        if bin.is_file():
            result=subprocess.run([str(bin),'--dx-preview','d3d11'],capture_output=True,text=True,timeout=5)
            self.assertEqual(result.returncode,2)
            self.assertIn('requires Windows',result.stdout)

if __name__=='__main__': unittest.main()
