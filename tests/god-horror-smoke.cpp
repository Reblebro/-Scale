#include "../src/atmosphere.hpp"
#include "../src/contact-rig.hpp"
#include "../src/god-horror.hpp"
#include "../src/god-identity.hpp"
#include <algorithm>
#include <cassert>
#include <cmath>
#include <iostream>
#include <tuple>
#include <vector>

namespace {
bool close(double a,double b,double eps=1e-9){return std::abs(a-b)<eps;}
bool validNormals(const Geometry& g,double tolerance=.003){
    if(g.points.empty() || g.points.size()%3)return false;
    for(const auto& v:g.points){
        if(!std::isfinite(v.x)||!std::isfinite(v.y)||!std::isfinite(v.z)||
           !std::isfinite(v.nx)||!std::isfinite(v.ny)||!std::isfinite(v.nz)||
           !std::isfinite(v.r)||!std::isfinite(v.g)||!std::isfinite(v.b))return false;
        if(std::abs(length({v.nx,v.ny,v.nz})-1.)>=tolerance)return false;
    }
    return true;
}
contact::Queries flatGround(){
    contact::Queries ground;
    ground.cast=[](Vec from,Vec d,double reach)->std::optional<contact::Surface>{
        if(d.y>=-1e-9 || from.y<=0)return {};
        const double t=-from.y/d.y;
        if(t>reach)return {};
        return contact::Surface{from+d*t,{0,1,0},{}};
    };
    ground.follow=[](contact::Surface&){return true;};
    return ground;
}
}

int main(){
    // Official player-facing name keeps its literal quotes; legacy internal
    // identifiers and save keys remain `witness`.
    static_assert(god::OfficialName=="\"god.\"");
    static_assert(god::OfficialName.size()==6);
    static_assert(god::LegacySaveId=="witness");

    // Original anatomy constants: the tilted skull, off-centre hinged jaw and
    // slack resting gape are all real, bounded values.
    const Vec hinge=godhorror::jawHinge();
    assert(std::isfinite(hinge.x)&&std::isfinite(hinge.y)&&std::isfinite(hinge.z));
    assert(hinge.x>.005 && hinge.x<.020 && hinge.y<-.035 && hinge.z<-.060 && hinge.z>-.080);
    assert(godhorror::RestGape>.020 && godhorror::RestGape<.050);
    assert(godhorror::RestShift>.004 && godhorror::RestShift<.016);
    const Vec raw{.012,.25,-.08};
    const Vec tilted=godhorror::cranialCant(raw);
    assert(close(length(tilted),length(raw),1e-12));
    assert(std::abs(tilted.x-raw.x)>.02 && tilted.y<raw.y);

    // Motion language: long stretches of held stillness interrupted by short,
    // uneven catches that rise much faster than they decay.
    double quiet=0,peakCatch=0,previous=0;
    int catches=0;
    for(int i=0;i<7300;i++){
        const double t=i*.001;
        const double pulse=godhorror::catchPulse(t);
        assert(std::isfinite(pulse) && pulse>=0. && pulse<=1.05);
        if(pulse<.02)quiet+=1;
        peakCatch=std::max(peakCatch,pulse);
        if(pulse>.25 && previous<=.25)++catches;
        previous=pulse;
    }
    assert(quiet>7300*.70);
    assert(peakCatch>.75 && catches>=3);
    assert(godhorror::catchPulse(.85+.075)>.60);
    assert(godhorror::catchPulse(.85+.60)<godhorror::catchPulse(.85+.075));
    assert(godhorror::catchPulse(std::nan(""))==0.);

    assert(godhorror::lockPulse(-1.)==0. && godhorror::lockPulse(std::nan(""))==0.);
    assert(godhorror::lockPulse(0.)==0.);
    assert(godhorror::lockPulse(.22)>.60);
    assert(godhorror::lockPulse(1.5)<.15 && godhorror::lockPulse(5.)<.02);

    // Stillness is strongest when watching; movement releases the body.
    assert(close(godhorror::stillness(true,0.),1.));
    assert(close(godhorror::stillness(false,0.),.8));
    assert(close(godhorror::stillness(true,.5),.5));
    assert(godhorror::stillness(true,1.)==0. && godhorror::stillness(false,2.)==0.);

    // Head, jaw, gaze and tilt curves stay bounded, move, and go quiet while
    // the creature is walking.
    double minNod=1e9,maxNod=-1e9,minJaw=1e9,maxJaw=-1e9,minTilt=1e9,maxTilt=-1e9;
    double maxGaze=0,maxLockPulse=0,maxBreath=0;
    for(int i=0;i<6000;i++){
        const double t=i*.01;
        const double observed=godhorror::headNod(t,true,0.);
        const double blind=godhorror::headNod(t,false,0.);
        assert(std::isfinite(observed)&&std::isfinite(blind));
        assert(std::abs(observed)<.20 && std::abs(blind)<.20);
        minNod=std::min(minNod,observed);maxNod=std::max(maxNod,observed);
        assert(godhorror::headNod(t,true,1.)==0. && godhorror::headNod(t,false,1.)==0.);
        const double jaw=godhorror::jawGape(t,true,0.);
        assert(std::isfinite(jaw) && jaw>=0. && jaw<.08);
        minJaw=std::min(minJaw,jaw);maxJaw=std::max(maxJaw,jaw);
        assert(godhorror::jawGape(t,true,1.)==0.);
        const double tilt=godhorror::headTilt(t,true,0.);
        assert(std::isfinite(tilt) && std::abs(tilt)<.12);
        minTilt=std::min(minTilt,tilt);maxTilt=std::max(maxTilt,tilt);
        assert(godhorror::headTilt(t,true,1.)==0.);
        const double gaze=godhorror::gazeCatch(t,true);
        assert(std::isfinite(gaze) && gaze>=0. && gaze<.09);
        maxGaze=std::max(maxGaze,gaze);
        assert(godhorror::gazeCatch(t,false)==0.);
        maxLockPulse=std::max(maxLockPulse,godhorror::lockPulse(t));
        const double breath=godhorror::breath(t);
        assert(std::isfinite(breath) && std::abs(breath)<=1.);
        maxBreath=std::max(maxBreath,breath);
    }
    assert(maxNod-minNod>.06 && minJaw<.008 && maxJaw>.012);
    assert(maxTilt-minTilt>.03 && maxGaze>.055 && maxLockPulse>.90 && maxBreath>.98);

    // Geometry: the moving jaw is an exact partition of the full head, so the
    // animated mouth never duplicates or loses triangles.
    Geometry complete,skull,jaw;
    witnessHead(complete);
    witnessHead(skull,&jaw);
    assert(!complete.points.empty() && complete.points.size()%3==0);
    assert(skull.points.size()+jaw.points.size()==complete.points.size());
    assert(complete.points.size()>120000 && complete.points.size()<170000);
    assert(jaw.points.size()>12000);
    assert(validNormals(complete,.001) && validNormals(skull,.001) && validNormals(jaw,.001));
    auto sorted=[](const Geometry& g){
        std::vector<std::tuple<float,float,float,float>> out;
        out.reserve(g.points.size());
        for(const auto& v:g.points)out.emplace_back(v.x,v.y,v.z,v.id);
        std::sort(out.begin(),out.end());
        return out;
    };
    Geometry merged=skull;
    merged.points.insert(merged.points.end(),jaw.points.begin(),jaw.points.end());
    assert(sorted(merged)==sorted(complete));

    std::size_t bone=0,teeth=0,skinVerts=0,lids=0;
    double brightestBone=0,darkestBone=1;
    const float jawMinY=std::min_element(jaw.points.begin(),jaw.points.end(),
        [](const Vertex& a,const Vertex& b){return a.y<b.y;})->y;
    int jawRight=0,jawLeft=0;
    double jawXSum=0;
    for(const auto& v:complete.points){
        const int id=int(v.id);
        if(id==WitnessBoneTexture){++bone;brightestBone=std::max(brightestBone,double(v.r));darkestBone=std::min(darkestBone,double(v.r));}
        else if(id==WitnessToothTexture)++teeth;
        else if(id==WitnessSkinTexture)++skinVerts;
        else if(id==WitnessLidTexture)++lids;
        else assert(false && "head contains an unexpected material");
    }
    for(const auto& v:jaw.points){jawXSum+=v.x;if(v.x>0)++jawRight;else if(v.x<0)++jawLeft;}
    assert(bone>110000 && teeth>500 && skinVerts>1500 && lids>500);
    assert(brightestBone>.60 && darkestBone<.020);
    // The chin has drifted toward the right and the mandible is not mirrored.
    const double jawCentroid=jawXSum/double(jaw.points.size());
    assert(jawCentroid>.001 && std::abs(jawRight-jawLeft)>jawRight*.01);
    assert(jawMinY<-.28);

    // Deeper, asymmetric eye sockets in the actual triangles; the right eye
    // sits farther forward than the left. The clouded eye is the larger one.
    const auto faceDepth=[&](double x,double y){
        const Vec from{x,y,.6},dir{0,0,-1};
        double depth=-1;
        for(std::size_t i=0;i<complete.points.size();i+=3){
            const auto point=[](const Vertex& v){return Vec{v.x,v.y,v.z};};
            const Vec a=point(complete.points[i]),b=point(complete.points[i+1]),c=point(complete.points[i+2]);
            const Vec e=b-a,f=c-a,h=cross(dir,f);
            const double det=dot(e,h);
            if(std::abs(det)<1e-12)continue;
            const Vec q=from-a;
            const double u=dot(q,h)/det,v=dot(dir,cross(q,e))/det,t=dot(f,cross(q,e))/det;
            if(u>=0 && v>=0 && u+v<=1 && t>=0)depth=std::max(depth,from.z-t);
        }
        return depth;
    };
    // witnessHead(), witnessSocket() and witnessEye() share uncanted skull
    // space; gameplay and the menu apply cranialCant to all three together.
    const Vec leftSocket=witnessSocket(-1);
    const Vec rightSocket=witnessSocket(1);
    assert(leftSocket.y>rightSocket.y+.008);
    const double leftDepth=faceDepth(leftSocket.x,leftSocket.y);
    const double rightDepth=faceDepth(rightSocket.x,rightSocket.y);
    const double brow=faceDepth(-.10,.204);
    assert(brow-leftDepth>.085 && brow-rightDepth>.080);
    assert(rightDepth-leftDepth>.010);
    const double mouthDepth=faceDepth(-.013,-.20207),chinDepth=faceDepth(-.013,-.28646);
    assert(mouthDepth+.045<chinDepth);
    const double nasalBridge=faceDepth(.008,-.0466),nasalLeft=faceDepth(-.006,-.0466),nasalRight=faceDepth(.022,-.0466);
    assert(nasalBridge>nasalLeft+.055 && nasalBridge>nasalRight+.055);

    double eyeRadius[2]{};
    for(int side:{-1,1}){
        Geometry eye;
        witnessEye(eye,side<0);
        assert(validNormals(eye,.003));
        assert(eye.points.size()>2000);
        double radius=0,front=-1,minU=1,maxU=0,minV=1,maxV=0;
        for(const auto& v:eye.points){
            assert(int(v.id)==WitnessEyeTexture);
            radius=std::max(radius,length({v.x,v.y,v.z}));
            front=std::max(front,double(v.z));
            minU=std::min(minU,double(v.u));maxU=std::max(maxU,double(v.u));
            minV=std::min(minV,double(v.v));maxV=std::max(maxV,double(v.v));
        }
        eyeRadius[side<0?0:1]=radius;
        // Spherical UVs drive the cataract and vein shader; they must not be
        // left at the old all-zero default.
        assert(maxU>.95 && minU<.05 && maxV>.95 && minV<.03);
        const Vec socket=side<0?leftSocket:rightSocket;
        assert(socket.z-radius<faceDepth(socket.x,socket.y)-.015);
        assert(socket.z+front>faceDepth(socket.x,socket.y)+.035);
    }
    assert(eyeRadius[0]>eyeRadius[1]+.004);

    // The posed body keeps its torn skin, mantle and finite normals, and the
    // held watch posture suppresses idle sway without freezing contact IK.
    const auto ground=flatGround();
    const contact::Frame frame{{},1,0};
    contact::Rig drift,held;
    for(int i=0;i<180;i++){
        drift.update(frame,true,false,false,{},5.1,1./60.,ground);
        held.stillness=1.;
        held.update(frame,true,false,false,{},5.1,1./60.,ground);
    }
    double driftPath=0,heldPath=0;
    Vec lastDrift=drift.pose.neck,lastHeld=held.pose.neck;
    for(int i=0;i<120;i++){
        drift.update(frame,true,false,false,{},5.1,1./60.,ground);
        held.stillness=1.;
        held.update(frame,true,false,false,{},5.1,1./60.,ground);
        driftPath+=length(drift.pose.neck-lastDrift);
        heldPath+=length(held.pose.neck-lastHeld);
        lastDrift=drift.pose.neck;lastHeld=held.pose.neck;
    }
    assert(driftPath>.001 && heldPath*3.<driftPath);
    WitnessSkin skin;skin.build(false);
    Geometry body;skin.pose(body,held.pose);
    assert(validNormals(body,.004));
    std::size_t bodySkin=0,mantle=0;
    for(const auto& v:body.points){
        if(int(v.id)==WitnessSkinTexture)++bodySkin;
        else if(int(v.id)==WitnessMantleTexture)++mantle;
    }
    assert(bodySkin>1500 && mantle>1000);
    WitnessSkin proxy;proxy.build(true);
    Geometry proxyBody;proxy.pose(proxyBody,held.pose);
    assert(validNormals(proxyBody,.004));
    assert(proxyBody.points.size()<body.points.size());
    assert(body.points.size()>proxyBody.points.size()+2000);

    std::cout<<"PASS god identity, motion catches, head/jaw partition, deeper asymmetric sockets, "
        <<"wet lid/skin geometry, eye UVs, stillness damping; head "<<complete.points.size()/3
        <<" triangles, skin "<<skinVerts<<" verts, lids "<<lids<<", held/drift neck path "
        <<heldPath<<"/"<<driftPath<<"\n";
}
