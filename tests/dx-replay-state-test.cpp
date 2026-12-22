#include "dx-frame.hpp"
#include "dx-replay-state.hpp"
#include <array>
#include <cassert>
#include <iostream>
int main(){
    using namespace dxreplay;
    static_assert(validPacketFlags(1,63) && validPacketFlags(2,63));
    static_assert(!validPacketFlags(1,LessEqual) && !validPacketFlags(2,LessEqual));
    static_assert(validPacketFlags(3,LessEqual) && !validPacketFlags(3,128));
    static_assert(!pipelineState(DepthWrite|LessEqual).depthWrite);
    static_assert(!pipelineState(DepthWrite|LessEqual).lessEqual);
    static_assert(pipelineState(DepthTest|DepthWrite).depthWrite);
    static_assert(pipelineState(DepthTest|LessEqual|CullBack|Alpha)==PipelineState{true,false,true,true,true});
    std::array<bool,ReplayPsoCount> found{};
    std::array<PipelineState,ReplayPsoCount> policy{};
    for(unsigned bits=0;bits<=PacketFlagMask;++bits){
        const auto state=pipelineState(bits);
        const auto key=pipelineKey(state);
        assert(key<ReplayPsoCount);
        assert(!found[key]||policy[key]==state);
        found[key]=true;policy[key]=state;
        assert(pipelineKey(bits)==pipelineKey(bits^(Terrain|TwoSided)));
    }
    unsigned count=0;for(bool ok:found)count+=ok;
    assert(count==20); // four raster/blend choices times five legal depth choices
    View camera;camera.right={1,0,0};camera.up={0,1,0};camera.forward={0,0,-1};
    const auto a=dxframe::projectCaptured(camera,1280,720,{-1,-1,-4});
    const auto b=dxframe::projectCaptured(camera,1280,720,{1,-1,-4});
    const auto c=dxframe::projectCaptured(camera,1280,720,{0,1,-4});
    const auto xy=[](const auto& p){return std::array<double,2>{p[0]/p[3],p[1]/p[3]};};
    const auto x=xy(a),y=xy(b),z=xy(c);
    const auto orient=[](const auto& p,const auto& q,const auto& r){
        return (q[0]-p[0])*(r[1]-p[1])-(q[1]-p[1])*(r[0]-p[0]);
    };
    assert(orient(x,y,z)>0 && orient(x,z,y)<0);
    const auto upper=[](const auto& p){return std::array<double,2>{p[0],-p[1]};};
    // D3D framebuffer numeric y points down, so negative determinant is
    // visual CCW at the output. GL lower-left is positive for same draw.
    assert(orient(upper(x),upper(y),upper(z))<0);
    std::cout<<"PASS v1/v2/v3 state masks, 20 bounded PSO policies, captured GL-to-DX winding\n";
}
