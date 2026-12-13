#include "../src/vr-stereo.hpp"
#include <cassert>
#include <iostream>
using namespace scalevr;
static bool close(double a,double b){return std::abs(a-b)<1e-5;}
static std::array<double,4> transform(const Matrix& m,Vec v){
    std::array<double,4> r{};
    for(int i=0;i<4;i++)r[i]=m[i]*v.x+m[4+i]*v.y+m[8+i]*v.z+m[12+i];
    return r;
}
int main(){
    Pose p{{1,2,3},{0,0,0,1}};
    auto v=view(p);auto eye=transform(v,p.position);
    assert(close(eye[0],0)&&close(eye[1],0)&&close(eye[2],0));
    auto ahead=transform(v,{1,2,2});assert(close(ahead[2],-1));
    auto turned=rotate({0,std::sqrt(.5),0,std::sqrt(.5)},{0,0,-1});
    assert(close(turned.x,-1)&&close(turned.z,0));
    Fov f{-.9,.7,-.65,.85};auto m=projection(f,.05,200);
    auto l=transform(m,{std::tan(f.left),0,-1}),r=transform(m,{std::tan(f.right),0,-1});
    auto d=transform(m,{0,std::tan(f.down),-1}),u=transform(m,{0,std::tan(f.up),-1});
    assert(close(l[0]/l[3],-1)&&close(r[0]/r[3],1));
    assert(close(d[1]/d[3],-1)&&close(u[1]/u[3],1));
    auto n=transform(m,{0,0,-.05}),far=transform(m,{0,0,-200});
    assert(close(n[2]/n[3],-1)&&close(far[2]/far[3],1));
    Pose left{{-.032,0,0},{}},right{{.032,0,0},{}};
    assert(close(length(worldPosition(right,{},.25)-worldPosition(left,{},.25)),.016));
    assert(close(frameBudgetMs(72),13.8888889)&&close(frameBudgetMs(90),11.1111111));
    bool rejected=false;try{projection({1,-1,-.5,.5},.1,10);}catch(const std::invalid_argument&){rejected=true;}assert(rejected);
    rejected=false;try{view({{}, {0,0,0,0}});}catch(const std::invalid_argument&){rejected=true;}assert(rejected);
    std::cout<<"PASS OpenXR eye pose, asymmetric frustum, world-scale IPD, clip depth and frame budgets\n";
}
