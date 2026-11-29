"""Verifiable contracts for GPU allocation recovery and native backend discovery."""
import pathlib
import shutil
import subprocess
import tempfile
import unittest

ROOT = pathlib.Path(__file__).resolve().parents[1]

class RendererResilienceTests(unittest.TestCase):
    def test_gpu_sizing_and_failure_latch(self):
        self._run_smoke('render-target-policy-smoke.cpp')

    def test_vulkan_queue_and_swapchain_prerequisites(self):
        self._run_smoke('vulkan-prerequisites-smoke.cpp')

    def _run_smoke(self, source):
        compiler = shutil.which('g++') or shutil.which('c++')
        if not compiler:
            self.skipTest('No native C++ compiler available')
        with tempfile.TemporaryDirectory(prefix='scale-backend-test-') as temp:
            exe = pathlib.Path(temp) / 'smoke'
            subprocess.run([compiler,'-std=c++20','-O0','-Wall','-Wextra',
                            str(ROOT/'tests'/source),'-o',str(exe)],check=True,timeout=30)
            test=subprocess.run([str(exe)],capture_output=True,text=True,timeout=8)
            self.assertEqual(test.returncode,0,test.stderr)
            self.assertIn('PASS:',test.stdout)

    def test_fbo_failure_does_not_reset_saved_quality(self):
        src = (ROOT/'src/render.cpp').read_text()
        self.assertIn('failedTargets_.fail(key)',src)
        self.assertIn('failedTargets_.blocked(key)',src)
        self.assertIn('using direct OpenGL for this configuration (saved quality settings preserved)',src)
        self.assertNotIn('graphics_.resolution=100;graphics_.aa=graphics_.bloom',src)
        self.assertIn('graphicsbackend::planTargets',src)
        self.assertIn('const auto sceneError=glGetError()',src)

    def test_vulkan_uses_graphics_queues_and_swapchain(self):
        src=(ROOT/'src/vulkan-capabilities.hpp').read_text()
        self.assertIn('vkGetPhysicalDeviceQueueFamilyProperties',src)
        self.assertIn('VK_KHR_swapchain',src)
        self.assertIn('Native raster prerequisites:',src)
        self.assertIn('scene renderer still unimplemented',src)

if __name__=='__main__': unittest.main()
