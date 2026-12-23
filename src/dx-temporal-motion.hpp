#pragma once
// Native live temporal correspondence. No replay archive or save changes.
// Each mesh carries an ephemeral identity and retains real previous vertices,
// poses, wind and camera basis. Unknown topology is reactive, never guessed.
#include "dx-replay.hpp"
#include "dlss-integration.hpp"
#include <unordered_map>
namespace dxtemporal {
inline std::optional<dxframe::Matrix> inverse(const dxframe::Matrix& matrix){
    double a[4][8]{};
    for(int i=0;i<4;++i){for(int j=0;j<4;++j)a[i][j]=matrix.at(i,j);a[i][i+4]=1;}
    for(int i=0;i<4;++i){
        int p=i;for(int j=i+1;j<4;++j)if(std::abs(a[j][i])>std::abs(a[p][i]))p=j;
        if(!std::isfinite(a[p][i])||std::abs(a[p][i])<1e-12)return {};
        for(int j=0;j<8;++j)std::swap(a[i][j],a[p][j]);
        const double d=a[i][i];for(double& v:a[i])v/=d;
        for(int k=0;k<4;++k)if(k!=i){const double f=a[k][i];for(int j=0;j<8;++j)a[k][j]-=f*a[i][j];}
    }
    dxframe::Matrix result;
    for(int i=0;i<4;++i)for(int j=0;j<4;++j){result.at(i,j)=float(a[i][j+4]);if(!std::isfinite(result.at(i,j)))return {};}
    return result;
}
struct ClipBridge {dxframe::Matrix projection,inverseProjection,toPrevious,toCurrent;};
inline std::optional<ClipBridge> clipBridge(const View& current,const View& prior,unsigned w,unsigned h){
    if(!w||!h||!dxframe::finite(current.camera)||!dxframe::finite(prior.camera)||
       dxframe::logarithmicDepth(current)||dxframe::logarithmicDepth(prior))return {};
    const auto p=dxframe::projection(current.fov,float(w)/h,float(current.near),float(current.far));
    const auto ip=inverse(p);
    const auto curr=dxframe::capturedRelativeVP(current,w,h);
    const auto inv=inverse(curr);
    if(!ip||!inv)return {};
    dxframe::Matrix translation{};for(int i=0;i<4;++i)translation.at(i,i)=1;
    const Vec change=current.camera-prior.camera;
    translation.at(3,0)=float(change.x);translation.at(3,1)=float(change.y);translation.at(3,2)=float(change.z);
    const auto prev=dxframe::product(translation,dxframe::capturedRelativeVP(prior,w,h));
    const auto toPrev=dxframe::product(*inv,prev);
    auto toCurrent=inverse(toPrev);if(!toCurrent)return {};
    return ClipBridge{p,*ip,toPrev,*toCurrent};
}
struct MotionVertex {
    std::array<float,4> previousClip{};
    float reactive=1.f,valid=0.f;
};
static_assert(sizeof(MotionVertex)==24);
struct Snapshot {
    View view{};
    unsigned width{},height{};int detail{};
    std::vector<renderpacket::MeshDraw> draws;
    bool valid{};
};
struct Batch {
    std::vector<MotionVertex> vertices;
    unsigned matchedDraws{},rejectedDraws{};
    bool reset=true;
};
inline constexpr double renderRatio(int mode){
    return mode==1?2./3.:mode==2?.58:mode==3?.5:1.;
}
inline constexpr std::uint64_t historyBytes(unsigned inputW,unsigned inputH,unsigned outputW,unsigned outputH){
    // RG16F motion + RG16F reactive/previous depth plus two output HDR/depth pairs.
    return 8ull*inputW*inputH+24ull*outputW*outputH;
}
inline constexpr std::uint64_t HistoryGeometryCap=192ull<<20,MotionBufferCap=128ull<<20;
inline Snapshot snapshot(const renderpacket::Frame& frame){
    Snapshot previous;previous.view=frame.view;previous.width=unsigned(frame.drawableWidth);
    previous.height=unsigned(frame.drawableHeight);previous.detail=frame.settings.detail;
    if(!frame.complete||frame.drawableWidth<1||frame.drawableHeight<1)return previous;
    std::uint64_t bytes=0;
    for(const auto& command:frame.commands)if(const auto* d=std::get_if<renderpacket::MeshDraw>(&command);
        d&&d->target==renderpacket::Target::Scene&&d->geometry){
        const auto size=std::uint64_t(d->geometry->vertices.size())*sizeof(Vertex)+
            std::uint64_t(d->geometry->indices.size())*sizeof(unsigned);
        if(size>HistoryGeometryCap-bytes){previous.draws.clear();return previous;}
        bytes+=size;previous.draws.push_back(*d);
    }
    previous.valid=true;return previous;
}
inline bool topology(const renderpacket::MeshDraw& a,const renderpacket::MeshDraw& b){
    if(!a.identity||a.identity!=b.identity||!a.geometry||!b.geometry||
        a.indexed!=b.indexed||a.elementCount!=b.elementCount||
        a.geometry->vertices.size()!=b.geometry->vertices.size()||
        a.insideCut!=b.insideCut||a.cut.has_value()!=b.cut.has_value())return false;
    if(a.cut&&(length(a.cut->lo-b.cut->lo)>1e-8||length(a.cut->hi-b.cut->hi)>1e-8))return false;
    if(a.geometry==b.geometry)return true;
    if(!a.indexed)return false; // streamed triangle order is not an identity
    return a.geometry->indices==b.geometry->indices;
}
inline bool resetHistory(const renderpacket::Frame& now,const Snapshot& old){
    if(!old.valid||now.drawableWidth!=int(old.width)||now.drawableHeight!=int(old.height))return true;
    const auto& a=now.view;const auto& b=old.view;
    if(!dxframe::finite(a.camera)||!dxframe::finite(b.camera)||a.detailBody<=0||b.detailBody<=0)return true;
    return std::abs(std::log2(a.detailBody/b.detailBody))>.07||
        length(a.camera-b.camera)>std::max(1.e-6,4.*a.detailBody)||
        dot(a.forward,b.forward)<.7||std::abs(a.fov-b.fov)>.01||
        dxframe::logarithmicDepth(a)!=dxframe::logarithmicDepth(b)||
        a.effectTime+1.e-6<b.effectTime||a.effectTime-b.effectTime>.5;
}
inline float reactive(float material,float emissive,bool twoSided){
    const int layer=int(material);
    if(layer==Water)return .85f;
    if(layer==Leaves||twoSided)return .65f;
    if(emissive>.05f||layer==Lamp||layer==Lantern)return std::clamp(.45f+emissive*.4f,.45f,1.f);
    return 0.f;
}
inline std::array<float,2> motionUv(const std::array<float,4>& now,const std::array<float,4>& previous){
    if(now[3]<=1.e-9f||previous[3]<=1.e-9f)return {};
    return {std::clamp((previous[0]/previous[3]-now[0]/now[3])*.5f,-1.f,1.f),
            std::clamp((now[1]/now[3]-previous[1]/previous[3])*.5f,-1.f,1.f)};
}
inline Batch build(const renderpacket::Frame& now,const Snapshot& old){
    Batch batch;batch.reset=resetHistory(now,old);
    std::size_t count=0;
    for(const auto& command:now.commands)if(const auto* d=std::get_if<renderpacket::MeshDraw>(&command);
        d&&d->target==renderpacket::Target::Scene&&d->geometry){
        if(d->geometry->vertices.size()>MotionBufferCap/sizeof(MotionVertex)-count)throw std::runtime_error("temporal motion buffer exceeds bounded geometry budget");
        count+=d->geometry->vertices.size();
    }
    batch.vertices.reserve(count);
    std::unordered_map<std::uint64_t,std::vector<std::size_t>> candidates;
    std::vector<bool> consumed(old.draws.size());
    if(!batch.reset)for(std::size_t i=0;i<old.draws.size();++i)
        candidates[old.draws[i].identity].push_back(i);
    const auto vp=batch.reset?dxframe::Matrix{}:dxframe::capturedRelativeVP(old.view,old.width,old.height);
    const auto wind=dxwind::capture(old.view,old.detail);
    for(const auto& command:now.commands)if(const auto* d=std::get_if<renderpacket::MeshDraw>(&command);
        d&&d->target==renderpacket::Target::Scene&&d->geometry){
        const renderpacket::MeshDraw* prior=nullptr;
        double best=1.e30,second=1.e30;std::size_t selected=0;
        const auto it=candidates.find(d->identity);
        if(it!=candidates.end())for(auto i:it->second){
            if(consumed[i]||!topology(*d,old.draws[i]))continue;
            const auto& q=old.draws[i];
            if(std::abs(std::log2(d->scale/q.scale))>.2)continue;
            const double cost=length(d->origin-q.origin);
            if(cost>std::max(now.view.detailBody*3.,d->localBounds.radius*d->scale*2.))continue;
            if(cost<best){second=best;best=cost;selected=i;}else second=std::min(second,cost);
        }
        // Multiple indistinguishable copies: don't assign guessed motion.
        if(best<1.e29&&(second-best>std::max(1.e-8,now.view.detailBody*.001))){
            consumed[selected]=true;prior=&old.draws[selected];++batch.matchedDraws;
        }else ++batch.rejectedDraws;
        for(std::size_t j=0;j<d->geometry->vertices.size();++j){
            MotionVertex m;
            if(prior){
                const auto& p=prior->geometry->vertices[j];
                const Vec q=dxwind::bend(dxframe::capturedPosition(old.view,prior->origin,
                    {p.x,p.y,p.z},prior->scale,prior->yaw,prior->pitch,prior->gait),p.id,wind);
                m.previousClip=dxframe::transform({float(q.x),float(q.y),float(q.z),1.f},vp);
                if(m.previousClip[3]>1.e-9f&&std::all_of(m.previousClip.begin(),m.previousClip.end(),[](float v){return std::isfinite(v);})){
                    m.valid=1.f;m.reactive=d->state.blend!=renderpacket::BlendMode::Disabled?1.f:reactive(p.id,d->emissive,d->twoSidedLeaf);
                }
            }
            batch.vertices.push_back(m);
        }
    }
    return batch;
}
}
