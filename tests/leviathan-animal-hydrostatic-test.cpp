#include "../src/leviathan-animal-hydrostatic.hpp"
#include "../src/leviathan-hydrostatic-mesh.hpp"
#include <cassert>
#include <iomanip>
#include <iostream>
using namespace leviathan;
struct Mesh{std::vector<Vec> vertices;std::vector<HydroTriangle> faces;};
static Mesh mesh(AnimalSurface s){
    constexpr unsigned R=19,N=24;
    Mesh m;m.vertices.push_back({0,0,s.a});
    for(unsigned i=1;i<=R;++i){
        double t=Pi*i/(R+1);
        for(unsigned j=0;j<N;++j){
            double p=2*Pi*j/N;
            m.vertices.push_back({s.b*std::sin(t)*std::cos(p),s.b*std::sin(t)*std::sin(p),s.a*std::cos(t)});
        }
    }
    const unsigned south=m.vertices.size();m.vertices.push_back({0,0,-s.a});
    for(unsigned j=0;j<N;++j)m.faces.push_back({0,1+j,1+(j+1)%N});
    for(unsigned i=0;i+1<R;++i)for(unsigned j=0;j<N;++j){
        const unsigned a=1+i*N+j,b=1+(i+1)*N+j,c=1+(i+1)*N+(j+1)%N,d=1+i*N+(j+1)%N;
        m.faces.push_back({a,b,c});m.faces.push_back({a,c,d});
    }
    for(unsigned j=0;j<N;++j)m.faces.push_back({1+(R-1)*N+j,south,1+(R-1)*N+(j+1)%N});
    return m;
}
static bool same(const RigidSwimBody& a,const RigidSwimBody& b){
    return a.body.position==b.body.position&&a.body.velocity==b.body.velocity&&a.angularMomentum==b.angularMomentum;
}
int main(){
    std::cout<<std::setprecision(12);
    RigidSwimBody sphere;sphere.body={SeaDensity*4*Pi/3,4*Pi/3,1.,0.,{},{}};
    sphere.inertia={1,1,1};
    for(int i=0;i<=200;++i){
        const double q=-1.+i*.01;const auto r=animalHydrostatic(sphere,2,q,SeaDensity);assert(r);
        const double f=(2+3*q-q*q*q)/4;
        assert(std::abs(r->submergedFraction-f)<1e-14);
        assert(length(r->torque)<1e-10);
        if(i>0&&i<200)assert(std::abs(r->buoyancyCenterOffset.y+3*std::pow(1-q*q,2)/(16*f))<1e-11);
    }
    unsigned cases=0;
    for(auto species:{ReefFish,Leviathan}){
        DynamicTail animal(species,{0,0,0});
        double maxVolume=0,maxTorque=0,maxHorizontal=0;
        for(int segment=0;segment<2;++segment){
            auto b=segment?animal.tail:animal.torso;
            b.body.position={};
            const double len=segment?animal.tailLength:species.length-animal.tailLength;
            const auto shape=*AnimalSurface::from(len,b.body.volume);
            const auto m=mesh(shape);
            for(double angle:{0.,.15,.4,.7853981633974483,1.2}){
                b.orientation={std::sin(angle/2),0,0,std::cos(angle/2)};
                const double radius=std::hypot(shape.b*std::cos(angle),shape.a*std::sin(angle));
                for(double q:{-1.2,-.9,-.5,0.,.5,.9,1.2}){
                    const auto a=animalHydrostatic(b,len,q*radius,SeaDensity);
                    const auto h=hydrostaticMesh(m.vertices,m.faces,b.body.position,b.orientation,q*radius,SeaDensity);
                    assert(a&&h);
                    const double ve=std::abs(a->displacedVolume-h->displacedVolume)/b.body.volume;
                    const double te=length(a->torque-h->torque)/(SeaDensity*Gravity*b.body.volume*shape.a);
                    const double he=std::hypot(h->force.x,h->force.z)/(SeaDensity*Gravity*b.body.volume);
                    maxVolume=std::max(maxVolume,ve);maxTorque=std::max(maxTorque,te);maxHorizontal=std::max(maxHorizontal,he);
                    assert(ve<.025&&te<.015&&he<1e-9);
                    if(q==0 && angle>0)assert(a->torque.x<0);
                    if(q>=1)assert(a->submergedFraction==1&&a->torque==Vec{});
                    if(q<=-1)assert(a->submergedFraction==0&&a->force==Vec{});
                    ++cases;
                }
            }
        }
        // Fully submerged neutral pair: no duplicate gravity or force.
        DynamicTail neutral(species,{0,-100,0});
        const auto original=neutral;
        auto full=applyAnimalHydrostaticPair(neutral,0,SeaDensity);assert(full);
        assert(length(neutral.momentum())<1e-10*species.mass&&length(neutral.angularMomentum())<1e-10);
        assert(neutral.torso.body.position==original.torso.body.position&&neutral.tail.body.position==original.tail.body.position);
        // Partial immersion at an inclined pose supplies genuine torque.
        animal.torso.orientation={std::sin(.2),0,0,std::cos(.2)};
        animal.tail.orientation=animal.torso.orientation;
        const auto old=animal;
        auto half=applyAnimalHydrostaticPair(animal,0,SeaDensity);assert(half);
        assert((*half)[0].submergedFraction==.5&&(*half)[1].submergedFraction==.5);
        assert(animal.torso.angularMomentum.x<0&&animal.tail.angularMomentum.x<0);
        assert(length(animal.momentum()-old.momentum()-Vec{0,-species.mass*Gravity*.5*Step,0})<1e-10*species.mass);
        // Late invalid tail state preserves the first body and phase.
        auto bad=old;bad.tail.orientation={0,0,0,2};const auto saved=bad;
        assert(!applyAnimalHydrostaticPair(bad,0,SeaDensity));
        assert(same(bad.torso,saved.torso)&&same(bad.tail,saved.tail)&&bad.phase==saved.phase);
        std::cout<<"W8_HYDRO length="<<species.length<<" max_mesh_volume_fraction_error="<<maxVolume
          <<" max_mesh_normalized_torque_error="<<maxTorque<<" max_mesh_horizontal_force_ratio="<<maxHorizontal
          <<" torso_half_torque_Nm="<<(*half)[0].torque.x<<" tail_half_torque_Nm="<<(*half)[1].torque.x
          <<" net_half_weight_N="<<species.mass*Gravity*.5<<" rollback=1\n";
    }
    std::cout<<"PASS 201 analytic sphere caps and "<<cases<<" independent tessellated segment comparisons\n";
}
