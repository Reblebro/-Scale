#include "../src/dx-lifecycle.hpp"
#include <cassert>
#include <iostream>
int main(){
 using namespace dxlifecycle;
 static_assert(softwareAdapter(true,0,0));
 static_assert(softwareAdapter(false,0x1414,0x008c));
 static_assert(!softwareAdapter(false,0x8086,0x5917));
 static_assert(!softwareAdapter(false,0x10de,0x2882));
 static_assert(!softwareAdapter(false,0x1414,0x5353));
 for(auto api : {Api::D3D11,Api::D3D12}){
  SurfaceState s(api);
  assert(!s.canRender());
  assert(!s.resized({0,800}) && s.minimized);
  s.created({1280,720});assert(s.canRender() && s.generation==1);
  assert(!s.requiresResize({1280,720}));
  assert(s.requiresResize({1920,1080}));
  assert(!s.resized({0,0}) && s.minimized && !s.canRender());
  assert(s.resized({1920,1080}) && s.canRender() && s.generation==2);
  s.fault(Failure::DeviceRemoved);assert(!s.canRender());
  assert(s.failure==Failure::DeviceRemoved);
  s.created({800,600});assert(s.canRender() && s.failure==Failure::None);
  assert(bounded({100000,50000}).width==16384);
  FrameFence f;f.submit(1);assert(!f.canReuse());f.complete(1);assert(f.canReuse());
  f.submit(2);assert(!f.canReuse());f.complete(1);assert(!f.canReuse());
  f.complete(2);assert(f.canReuse());
 }
 std::cout<<"PASS DX11/DX12: surface lifecycle, minimize/resize, fail-closed, fence reuse\n";
}
