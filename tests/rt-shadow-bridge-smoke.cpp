#include "../src/rt-shadow-bridge.hpp"
#include <cassert>
#include <iostream>
#include <limits>
#include <optional>
namespace {
struct Hit { double t;size_t triangle; };
std::optional<Hit> cast(const rtbridge::Request& r,Vec origin,Vec dir,double low,double high,size_t ignored=std::numeric_limits<size_t>::max()){
    std::optional<Hit> nearest;
    for(size_t i=0;i<r.vertices.size();i+=9){
        if(i/9==ignored)continue;
        const auto at=[&](size_t j){return Vec{r.vertices[j],r.vertices[j+1],r.vertices[j+2]};};
        Vec a=at(i),e1=at(i+3)-a,e2=at(i+6)-a;
        Vec h=cross(dir,e2);double determinant=dot(e1,h);
        if(std::abs(determinant)<1e-12)continue;
        Vec s=origin-a;double u=dot(s,h)/determinant;
        if(u<0||u>1)continue;
        Vec q=cross(s,e1);double v=dot(dir,q)/determinant;
        if(v<0||u+v>1)continue;
        double t=dot(e2,q)/determinant;
        if(t>low&&t<high){high=t;nearest=Hit{t,i/9};}
    }
    return nearest;
}
}
int main(int argc,char** argv){
    if(argc!=2)return 2;
    rtbridge::Request r;
    r.camera={0,0,1,.01f,1,0,0,1,0,1,0,16.f/9.f,-1,.65f,.35f,100};
    // Camera-relative ground and wall (camera y=2, z=-5).
    r.vertices={-12,-2,3,12,-2,3,12,-2,20, -12,-2,3,12,-2,20,-12,-2,20};
    assert(rtbridge::valid(r));
    auto p=rtbridge::transform({1,0,0},{2,3,4},2,Pi/2,0,0);
    assert(std::abs(p.x-2)<1e-8&&std::abs(p.z-2)<1e-8);
    std::vector<float> out;std::string error;
    if(!rtbridge::shadows(r,argv[1],out,error)){std::cerr<<error<<"\n";return error=="no ray-query Vulkan device"?77:1;}
    size_t groundHits=0;
    for(size_t i=0;i<out.size();i+=2){groundHits+=out[i]>0;if(out[i+1]!=0)return 1;}
    if(!groundHits)return 1;
    r.vertices.insert(r.vertices.end(),{-.8f,-2,9,.8f,-2,9,.8f,0,9, -.8f,-2,9,.8f,0,9,-.8f,0,9});
    if(!rtbridge::shadows(r,argv[1],out,error))return 1;
    size_t hits=0,shadows=0,expectedShadows=0,mismatch=0;
    const Vec sun=unit({r.camera[12],r.camera[13],r.camera[14]});
    for(unsigned y=0;y<rtbridge::Height;++y)for(unsigned x=0;x<rtbridge::Width;++x){
        const size_t i=2*(y*rtbridge::Width+x);
        Vec dir=unit({((x+.5)/rtbridge::Width*2-1)*r.camera[11],(y+.5)/rtbridge::Height*2-1,1});
        auto hit=cast(r,{},dir,r.camera[3]/dir.z,r.camera[15]/dir.z);
        bool expected=false;
        if(hit){
            double epsilon=std::max(double(r.camera[3])*.02,std::abs(hit->t)*.00001);
            expected=bool(cast(r,dir*hit->t+sun*epsilon,sun,epsilon,r.camera[15],hit->triangle));
        }
        hits+=out[i]>0;shadows+=out[i+1]==1;expectedShadows+=expected;
        mismatch+=(out[i+1]==1)!=expected;
    }
    std::cout<<"RT oracle ground hits="<<groundHits<<" hits="<<hits<<" shadow="<<shadows<<" expected="<<expectedShadows<<" mismatch="<<mismatch<<"\n";
    if(!hits||expectedShadows==0||mismatch>8||out.size()!=rtbridge::Width*rtbridge::Height*2)return 1;
    std::vector<float> second;
    rtbridge::Stats before{},after{};
    if(!rtbridge::shadows(r,argv[1],second,error,&before)||out!=second)return 1;
    if(!rtbridge::shadows(r,argv[1],second,error,&after)||out!=second||
        after.builds!=before.builds||after.reuses!=before.reuses+1)return 1;
    // Camera-only changes reuse the AS but must produce updated data.
    r.camera[7]=1.3f;
    if(!rtbridge::shadows(r,argv[1],second,error,&after)||second==out||after.builds!=before.builds)return 1;
    r.camera[7]=1;
    if(!rtbridge::shadows(r,argv[1],second,error,&after)||out!=second)return 1;
    // Translate the camera without changing the anchored geometry.
    r.camera[16]=.5f;
    if(!rtbridge::shadows(r,argv[1],second,error,&after)||second==out||after.builds!=before.builds)return 1;
    // Translation must agree with an independently rebased scene.
    auto rebased=r;
    rebased.camera[16]=0;
    for(size_t i=0;i<rebased.vertices.size();i+=3)rebased.vertices[i]-=.5f;
    std::vector<float> comparison;
    if(!rtbridge::shadows(rebased,argv[1],comparison,error,&after)||after.builds!=before.builds+1)return 1;
    for(size_t i=0;i<second.size();++i)
        if(std::abs(second[i]-comparison[i])>.0001f)return 1;
    if(rtbridge::sceneAnchor({-1,9,17})!=Vec{-8,8,16}||
       rtbridge::sceneAnchor({7.5,0,0})!=rtbridge::sceneAnchor({.5,0,0}))return 1;
    r.camera[16]=0;
    // A geometry edit must never reuse a stale acceleration structure.
    r.vertices.resize(18);
    if(!rtbridge::shadows(r,argv[1],second,error,&after)||after.builds!=before.builds+2)return 1;
    for(size_t i=1;i<second.size();i+=2)if(second[i]!=0)return 1;
    // Split a ground and wall into independently reusable BLAS objects.
    r.vertices.insert(r.vertices.end(),{-.8f,-2,9,.8f,-2,9,.8f,0,9, -.8f,-2,9,.8f,0,9,-.8f,0,9});
    r.ends={18,36};
    if(!rtbridge::shadows(r,argv[1],second,error,&before)||second!=out)return 1;
    for(size_t i=18;i<r.vertices.size();i+=3)r.vertices[i]+=1;
    if(!rtbridge::shadows(r,argv[1],second,error,&after)||second==out||
       after.blockBuilds!=before.blockBuilds+1||after.blockReuses!=before.blockReuses+1||after.pipelineBuilds!=before.pipelineBuilds)return 1;
    // Compare segmented geometry with a single-BLAS representation.
    auto segmented=second;
    r.ends.clear();
    if(!rtbridge::shadows(r,argv[1],second,error,&after))return 1;
    for(size_t i=0;i<second.size();++i)if(std::abs(second[i]-segmented[i])>.0001f)return 1;
    // Compare real TLAS rigid instance transforms against explicitly
    // transformed geometry and demand zero BLAS rebuild on motion.
    r.vertices=rebased.vertices;
    // Use the original fixture, not the previously camera-rebased variant.
    for(size_t i=0;i<r.vertices.size();i+=3)r.vertices[i]+=.5f;
    r.ends={18,36};r.transforms={rtbridge::Identity,rtbridge::Identity};
    if(!rtbridge::shadows(r,argv[1],second,error,&before))return 1;
    r.transforms[1]=rtbridge::instanceTransform({1,0,0},1,0,0);
    if(!rtbridge::shadows(r,argv[1],second,error,&after)||after.blockBuilds!=before.blockBuilds||
       after.blockReuses!=before.blockReuses+2||after.builds!=before.builds+1)return 1;
    auto baked=r;baked.transforms.clear();
    for(size_t i=18;i<baked.vertices.size();i+=3)baked.vertices[i]+=1;
    if(!rtbridge::shadows(baked,argv[1],comparison,error)||comparison.size()!=second.size())return 1;
    for(size_t i=0;i<second.size();++i)if(std::abs(second[i]-comparison[i])>.0001f)return 1;
    // Repeating the same mesh twice must allocate at most one new BLAS.
    r.transforms.clear();r.vertices.resize(18);
    auto triangleCopy=r.vertices;r.vertices.insert(r.vertices.end(),triangleCopy.begin(),triangleCopy.end());
    r.transforms={rtbridge::Identity,rtbridge::instanceTransform({0,3,0},.5,Pi/4,.2)};
    if(!rtbridge::shadows(r,argv[1],second,error,&before))return 1;
    r.transforms[1]=rtbridge::instanceTransform({1,3,0},.5,Pi/3,.1);
    if(!rtbridge::shadows(r,argv[1],second,error,&after)||after.blockBuilds!=before.blockBuilds||
        after.blockReuses!=before.blockReuses+2)return 1;
    // Verify nontrivial matrix convention against existing CPU transform.
    auto t=rtbridge::instanceTransform({2,3,4},.5,Pi/3,.1);
    Vec q{1,2,3},p2=rtbridge::transform(q,{2,3,4},.5,Pi/3,.1,0);
    Vec fromMatrix{t[0]*q.x+t[1]*q.y+t[2]*q.z+t[3],t[4]*q.x+t[5]*q.y+t[6]*q.z+t[7],t[8]*q.x+t[9]*q.y+t[10]*q.z+t[11]};
    assert(length(fromMatrix-p2)<1e-6);
    r.transforms[1]={};if(rtbridge::valid(r))return 1;
    r.transforms.clear();r.ends={17,36};if(rtbridge::valid(r))return 1;
    std::cout<<"PASS rigid TLAS instances: translation/rotation/scale reuse BLAS and translated mask matches baked geometry\n";
    const double micro=1./65536;
    assert(rtbridge::supportedScale(micro)&&rtbridge::sceneUnit(micro)==micro);
    assert(rtbridge::traceFar(64,micro)==256);
    const Vec far{2000,40,-2000},eye=far+Vec{2,3,4}*micro;
    const auto anchor=rtbridge::sceneAnchor(eye,micro);
    assert(length((eye-anchor)/micro-Vec{2,3,4})<1e-7);
    std::vector<float> clipped;
    rtbridge::localTriangle(clipped,{-2000,0,0},{2000,0,0},{0,0,2000});
    assert(!clipped.empty()&&clipped.size()%9==0);
    for(float x:clipped)assert(std::abs(x)<=512.001);
    const auto count=clipped.size();
    rtbridge::localTriangle(clipped,{600,0,0},{601,1,0},{602,0,1});
    assert(clipped.size()==count);
    std::cout<<"PASS scale-relative anchor and bounded micro geometry clipping\n";
    const std::array<rtbridge::CutPoint,3> triangle{{{{0,0,0},{0,0,0}},{{4,0,0},{4,0,0}},{{0,4,0},{0,4,0}}}};
    const Box cut{{0,0,-1},{2,2,1}};
    double inside=0,outside=0;
    rtbridge::cutTriangle(triangle,cut,true,[&](Vec a,Vec b,Vec c){inside+=.5*length(cross(b-a,c-a));});
    rtbridge::cutTriangle(triangle,cut,false,[&](Vec a,Vec b,Vec c){outside+=.5*length(cross(b-a,c-a));});
    assert(std::abs(inside-4)<1e-9&&std::abs(outside-4)<1e-9);
    auto ownerShift=triangle;
    for(auto& p:ownerShift)p.owner.z=1;
    double boundary=0;
    rtbridge::cutTriangle(ownerShift,cut,true,[&](Vec a,Vec b,Vec c){boundary+=.5*length(cross(b-a,c-a));});
    assert(boundary==0); // high face is outside, as in the raster shader
    std::cout<<"PASS raster-owner cut clipping conserves area and respects half-open bounds\n";
    std::cout<<"PASS independent BLAS reuse: changing wall rebuilds only wall, matches full scene\n";
    std::cout<<"PASS game ray-shadow bridge: independent geometric oracle and zero ground self-shadows\n";
    if(after.pipelineBuilds!=1)return 1;
    std::cout<<"PASS persistent ray compute pipeline: builds="<<after.pipelineBuilds<<"\n";
    std::cout<<"PASS ray scene cache builds="<<after.builds<<" reuses="<<after.reuses<<" camera changes and geometry invalidation\n";
}
