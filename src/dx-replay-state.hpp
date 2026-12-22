#pragma once
#include <cstddef>
namespace dxreplay {
enum Flag : unsigned {
    Terrain=1,TwoSided=2,Alpha=4,DepthTest=8,DepthWrite=16,CullBack=32,LessEqual=64
};
inline constexpr unsigned LegacyFlagMask=63,PacketFlagMask=127;
inline constexpr unsigned ReplayPsoCount=32;

struct PipelineState {
    bool depthTest{},depthWrite{},lessEqual{},cullBack{},straightAlpha{};
    friend constexpr bool operator==(PipelineState,PipelineState)=default;
};
constexpr PipelineState pipelineState(unsigned flags){
    const bool test=bool(flags&DepthTest);
    // OpenGL disables depth writes as well as comparisons when the depth
    // test is disabled; GL_DEPTH_WRITEMASK may nevertheless still be true.
    return {test,test&&bool(flags&DepthWrite),test&&bool(flags&LessEqual),
            bool(flags&CullBack),bool(flags&Alpha)};
}
constexpr unsigned pipelineKey(PipelineState s){
    return (s.depthTest?1u:0u)|(s.depthWrite?2u:0u)|(s.lessEqual?4u:0u)|
        (s.cullBack?8u:0u)|(s.straightAlpha?16u:0u);
}
constexpr unsigned pipelineKey(unsigned flags){return pipelineKey(pipelineState(flags));}
constexpr bool validPacketFlags(unsigned version,unsigned flags){
    return (flags & ~(version>=3?PacketFlagMask:LegacyFlagMask))==0;
}
} // namespace dxreplay
