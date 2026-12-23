#include "../src/vr-openxr-session.hpp"
#include "../src/vr-fractal-bridge.hpp"
#include <cassert>
#include <iostream>
#include <fstream>
#include <limits>
using namespace scalevr;
// Real CPU rasterization of the shared scene geometry, inside the mock
// runtime. No headset/GPU claim: two independently projected eye images.
struct EyePixels {
    static constexpr unsigned W=192,H=128;
    std::array<unsigned char,W*H*3> color{};
    std::array<float,W*H> depth{};
    unsigned trianglePixels{};
    EyePixels(){depth.fill(std::numeric_limits<float>::infinity());}
    void draw(const std::vector<TerrainVertex>& vertices,const Matrix& m){
        struct P{float x,y,z;};
        const auto project=[&](TerrainVertex v)->std::optional<P>{
            float a[4]{v.x,v.y,v.z,1},b[4]{};
            for(int row=0;row<4;++row)for(int col=0;col<4;++col)b[row]+=m[col*4+row]*a[col];
            if(b[3]<=0.0000001f)return {};
            return P{(b[0]/b[3]*.5f+.5f)*W,(.5f-b[1]/b[3]*.5f)*H,b[2]/b[3]};
        };
        const auto edge=[](P a,P b,float x,float y){return (b.x-a.x)*(y-a.y)-(b.y-a.y)*(x-a.x);};
        for(std::size_t i=0;i+2<vertices.size();i+=3){
            auto a=project(vertices[i]),b=project(vertices[i+1]),c=project(vertices[i+2]);
            if(!a||!b||!c)continue;
            const float ar=edge(*a,*b,c->x,c->y);if(std::abs(ar)<1e-8f)continue;
            const auto lo=[](float x,float y,float z,int max){return int(std::clamp(std::floor(std::min({x,y,z})),0.f,float(max)));};
            const auto hi=[](float x,float y,float z,int max){return int(std::clamp(std::ceil(std::max({x,y,z})),0.f,float(max)));};
            for(int y=lo(a->y,b->y,c->y,H-1);y<=hi(a->y,b->y,c->y,H-1);++y)
                for(int x=lo(a->x,b->x,c->x,W-1);x<=hi(a->x,b->x,c->x,W-1);++x){
                    const float p=edge(*b,*c,x+.5f,y+.5f)/ar,q=edge(*c,*a,x+.5f,y+.5f)/ar,r=1-p-q;
                    if(p<0||q<0||r<0)continue;
                    const float z=p*a->z+q*b->z+r*c->z;const unsigned n=unsigned(y)*W+unsigned(x);
                    if(z< -1.f||z>1.f||z>=depth[n])continue;
                    if(!std::isfinite(depth[n]))++trianglePixels;
                    depth[n]=z;const auto v=vertices[i];
                    color[3*n]=static_cast<unsigned char>(255*std::clamp(v.r,0.f,1.f));
                    color[3*n+1]=static_cast<unsigned char>(255*std::clamp(v.g,0.f,1.f));
                    color[3*n+2]=static_cast<unsigned char>(255*std::clamp(v.b,0.f,1.f));
                }
        }
    }
    void save(const std::string& path)const{
        std::ofstream file(path,std::ios::binary);file<<"P6\n"<<W<<" "<<H<<"\n255\n";
        file.write(reinterpret_cast<const char*>(color.data()),color.size());assert(file);
    }
};
struct Mock {
    SessionLifecycle lifecycle;SessionFrame frame;TrackingRig rig;FractalResidence room;
    unsigned begin{},end{},disarm{},sim{},eyeDraw{},submit{},empty{};
    bool held[2]{},writable[2]{},available[2]{true,true};
    bool shrink{},grow{};Vec head{0,1.5,0};double floor=.004;
    std::array<Matrix,2> eyes{};
    Mock(){
        auto site=fractal::conform({fractal::Kind::Waystone,{0,0,0},1234},[](double,double){return 0.;});
        assert(site);room.admit(*site);rig.origin={0,floor,.12};
    }
    void event(SessionEvent e){lifecycle.event(e,[&]{++begin;},[&]{++end;},[&]{++disarm;});}
    FrameOutcome next(bool render=true,bool valid=true,bool tracked=true,std::uint64_t ms=7'000'000){
        assert(lifecycle.running&&!lifecycle.exit);
        FrameInput in{render,valid,tracked,8'333'333,{{{{{-.032,1.5,0},{}},{-.78,.80,-.75,.75}},
            {{{.032,1.5,0},{}},{-.80,.78,-.75,.75}}}}};
        return frame.frame(in,[&](std::size_t e){assert(!held[e]);held[e]=true;return unsigned(e+3);},
            [&](std::size_t e,std::int64_t timeout){assert(held[e]&&!writable[e]);assert(timeout<=833333);return writable[e]=available[e];},
            [&](std::size_t e){assert(writable[e]&&held[e]);writable[e]=held[e]=false;},
            [&](const auto&){++sim;if(lifecycle.focused)fractalScale(rig,room,head,floor,shrink,grow);},
            [&](std::size_t e,const StereoView& v,unsigned image){
                assert(image==e+3&&writable[e]);++eyeDraw;
                auto worldPose=rig.toWorld(v.pose);
                eyes[e]=multiply(projection(v.fov,.025*rig.scale,100.),view(worldPose));
            },[&]{++disarm;},[&](bool actual){if(actual)++submit;else ++empty;},[&]{return ms;});
    }
    Vec foot()const {const auto p=rig.toWorld({head,{}}).position;return {p.x,floor,p.z};}
    void walkTo(double target,int axis=2){
        // Thumbstick action; use the real parent collision sweep and step support.
        for(int i=0;i<20000&&std::abs(foot()[axis]-target)>.0003;++i){
            Vec feet=foot();const double direction=target<feet[axis]?-1.:1.;
            const auto d=locomotion(axis==0?direction:0,axis==2?-direction:0,rig.yaw,rig.scale,1./120.);
            const double displacement=std::copysign(std::min(std::abs(d[axis]),std::abs(feet[axis]-target)),d[axis]);
            const auto movement=stepHorizontal(room,feet,rig.scale,axis,displacement,0.);
            rig.origin+=movement;floor+=movement.y;
            room.refresh(foot(),rig.scale);
        }
    }

};
int main(int argc,char** argv){
    Mock m;m.event(SessionEvent::ready);m.event(SessionEvent::ready);
    assert(m.begin==1&&m.lifecycle.running&&!m.lifecycle.focused);
    m.event(SessionEvent::focused);assert(m.lifecycle.focused);
    m.available[1]=false;assert(m.next()==FrameOutcome::imageWait&&m.sim==0&&m.eyeDraw==0);
    m.available[1]=true;assert(m.next()==FrameOutcome::submitted&&m.sim==1&&m.eyeDraw==2);
    assert(m.next(false)==FrameOutcome::runtimeSkip);assert(m.next(true,false)==FrameOutcome::invalidViews);
    // 1.50 m -> 2.34375 cm. Real stereo spacing scales exactly with the world.
    const auto before=m.foot();m.shrink=true;
    for(int i=0;i<6;++i)assert(m.next()==FrameOutcome::submitted);
    assert(m.rig.scale==fractal::RevealSize&&m.room.parentActive);
    assert(m.foot()==before); // never teleported on shrink
    auto left=m.rig.toWorld({{-.032,1.5,0},{}}).position,right=m.rig.toWorld({{.032,1.5,0},{}}).position;
    assert(std::abs(length(right-left)-.064*m.rig.scale)<1e-12&&m.eyes[0]!=m.eyes[1]);
    assert(!m.room.mesh().empty());
    m.shrink=false;m.walkTo(m.room.child->center.z+.008);
    const auto atHost=m.foot();assert(m.room.child->near(atHost,fractal::NestedEnter));
    m.shrink=true;for(int i=0;i<4;++i)m.next();
    assert(m.rig.scale==fractal::NestedSize&&m.room.childActive);
    assert(std::abs(m.foot().x-atHost.x)<1e-12&&std::abs(m.foot().z-atHost.z)<1e-12);
    const auto tinyMesh=m.room.mesh();assert(!tinyMesh.empty());
    // Drop through the carved altar into its actual nested terrain. Gravity
    // and sweep, not a destination assignment, move the head and feet.
    double velocity=0;
    for(int i=0;i<3000;++i){
        const double dy=settleFeet(m.room,m.foot(),m.rig.scale,0.,1./120.,velocity);
        m.floor+=dy;m.rig.origin.y+=dy;m.room.refresh(m.foot(),m.rig.scale);
    }
    assert(m.room.child->host.lo.y<m.foot().y&&m.foot().y<m.room.child->host.hi.y);
    assert(m.room.child->chamber.vault->contains(m.foot()-m.room.child->chamber.anchor.base));
    m.shrink=false;assert(m.next()==FrameOutcome::submitted);
    EyePixels leftEye,rightEye;leftEye.draw(tinyMesh,m.eyes[0]);rightEye.draw(tinyMesh,m.eyes[1]);
    assert(leftEye.trianglePixels>100&&rightEye.trianglePixels>100&&leftEye.color!=rightEye.color);
    if(argc==2){leftEye.save(std::string(argv[1])+"-left.ppm");rightEye.save(std::string(argv[1])+"-right.ppm");}
    std::cout<<"Actual mock CPU stereo raster pixels: "<<leftEye.trianglePixels<<", "<<rightEye.trianglePixels<<" (not hardware rendering)\n";

    const auto current=m.foot();const auto minScale=m.rig.scale;
    assert(!fractalScale(m.rig,m.room,m.head,m.floor,false,true));
    assert(m.rig.scale==minScale&&m.foot()==current);
    // Child geometry and restored host collision are the real desktop definitions.
    Vec inside=m.room.child->chamber.anchor.base+Vec{.014,.0009,.008};
    assert(m.room.collision(inside,fractal::NestedSize*2,true));
    assert(m.room.sweep(inside,fractal::NestedSize,2,-.04)>-.04);
    const Vec gem=m.room.child->chamber.anchor.base+m.room.child->chamber.relic;
    const auto countBefore=m.room.mesh().size();
    assert(m.room.interact(gem+Vec{0,0,.003},{0,0,-1},.004));
    assert(m.room.childFound&&m.room.mesh().size()+36==countBefore);
    assert(!m.room.interact(gem+Vec{0,0,.003},{0,0,-1},.004));

    // The desktop's original rear portal is the physically accessible
    // low-level escape; the south stair is too tall at this tier.
    m.walkTo(.014,0);m.walkTo(-.22);
    assert(m.foot().z<m.room.child->host.lo.z-.01);
    m.shrink=false;m.grow=true;
    for(int i=0;i<4;++i)m.next();
    assert(m.rig.scale==fractal::RevealSize&&!m.room.childActive);
    m.walkTo(-.36);for(int i=0;i<6;++i)m.next();
    assert(m.rig.scale==1.&&!m.room.parentActive&&m.room.mesh().empty());
    auto repeat=fractal::conform(m.room.parent->anchor,[](double,double){return 0.;});
    assert(repeat);m.room.admit(*repeat);assert(m.room.childFound&&!m.room.parentFound);

    m.grow=false;

    m.shrink=false;const auto sim=m.sim;m.next(true,true,false);assert(m.sim==sim);
    m.next(true,true,true,8'333'334);assert(m.frame.timing.target120Misses==1&&m.frame.timing.submitOverBudget==1);
    m.event(SessionEvent::visible);assert(!m.lifecycle.focused);
    m.event(SessionEvent::stopping);assert(m.end==1&&!m.lifecycle.running);
    m.event(SessionEvent::loss);assert(m.lifecycle.exit);
    assert(m.eyeDraw==2*m.submit);
    std::cout<<"PASS mock OpenXR state, real paired stereo poses/images, once-per-frame input, in-place 1.50m -> 2.34cm -> 1.46mm, actual fractal collision, invalid growth, strict 8.333ms telemetry (injected timings, not hardware FPS)\n";
}
