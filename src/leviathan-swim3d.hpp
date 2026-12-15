#pragma once
#include "leviathan-swimmer.hpp"
#include "vr-stereo.hpp"

namespace leviathan {
using Orientation=scalevr::Quaternion;
inline Orientation multiplyQ(Orientation a,Orientation b){
    Vec u{a.x,a.y,a.z},v{b.x,b.y,b.z};
    Vec p=v*a.w+u*b.w+cross(u,v);
    return scalevr::normalized({p.x,p.y,p.z,a.w*b.w-dot(u,v)});
}
inline Vec inverseRotate(Orientation q,Vec v){return scalevr::rotate({-q.x,-q.y,-q.z,q.w},v);}
struct RigidSwimBody {
    Body body{80.,80./SeaDensity,.48,.8,{0,-12,0},{}};
    Orientation orientation{};
    // Principal moments in body space (kg m^2); initial anthropometric proxy.
    Vec inertia{19.,3.,19.};
    Vec angularMomentum{};
    Vec inverseInertia(Vec v)const{
        Vec b=inverseRotate(orientation,v);
        return scalevr::rotate(orientation,{b.x/inertia.x,b.y/inertia.y,b.z/inertia.z});
    }
    Vec omega()const{return inverseInertia(angularMomentum);}
    Vec pointVelocity(Vec offset)const{return body.velocity+cross(omega(),offset);}
    double energy()const{return body.energy()+.5*dot(angularMomentum,omega());}
    bool valid()const{
        double norm=std::hypot(std::hypot(orientation.x,orientation.y),std::hypot(orientation.z,orientation.w));
        return body.valid()&&finite(inertia)&&inertia.x>0&&inertia.y>0&&inertia.z>0&&finite(angularMomentum)&&std::isfinite(norm)&&norm>1e-10;
    }
    // World-space angular momentum is authoritative. Re-evaluate omega at
    // a predicted midpoint orientation instead of freezing inverse inertia
    // at the beginning of a step. This is an explicit second-order rotation
    // approximation, not a constraint solve or exact energy-preserving map.
    // The pose is committed only if both translation and rotation are finite.
    bool advance(double dt){
        if(!valid()||!std::isfinite(dt)||dt<0||dt>Step)return false;
        if(dt==0)return true;
        const Vec nextPosition=body.position+body.velocity*dt;
        if(!finite(nextPosition))return false;
        const auto start=scalevr::normalized(orientation);
        auto rotateStep=[](Orientation q,Vec w,double duration)->std::optional<Orientation>{
            if(!finite(w))return {};
            const double speed=std::hypot(std::hypot(w.x,w.y),w.z);
            const double angle=speed*duration;
            if(!std::isfinite(angle))return {};
            if(speed<=1e-12)return q;
            const Vec axis=w/speed;
            const double s=std::sin(angle*.5);
            return multiplyQ({axis.x*s,axis.y*s,axis.z*s,std::cos(angle*.5)},q);
        };
        const auto middle=rotateStep(start,omega(),dt*.5);
        if(!middle)return false;
        const Vec local=inverseRotate(*middle,angularMomentum);
        const Vec midOmega=scalevr::rotate(*middle,{local.x/inertia.x,local.y/inertia.y,local.z/inertia.z});
        const auto next=rotateStep(start,midOmega,dt);
        if(!next)return false;
        orientation=*next;body.position=nextPosition;
        return true;
    }
};
struct ImpulseReport {double impulse{},work{};};
// Coupled point impulse, including the rotational effective mass.
// Trilinear weights preserve the application point's first spatial moment.
inline ImpulseReport pointImpulse(RigidSwimBody& b,LocalWater& water,Vec offset,Vec direction,double requested,double budget){
    if(!b.valid()||!finite(offset)||!finite(direction)||!std::isfinite(requested)||requested<=0||
       !std::isfinite(budget)||budget<0)return {};
    auto sample=water.sample(b.body.position+offset);if(!sample)return {};
    Vec n=unit(direction);if(length(n)<.5)return {};
    Vec torque=cross(offset,n);
    double inverse=1./b.body.mass+sample->inverseMass+dot(torque,b.inverseInertia(torque));
    double relative=dot(b.pointVelocity(offset)-sample->velocity,n);
    if(!std::isfinite(inverse)||inverse<=0||!std::isfinite(relative))return {};
    double j;
    if(budget==0){
        // Passive impulse never crosses equilibrium or creates energy.
        j=std::min(requested,std::max(0.,-relative/inverse));
    }else{
        double disc=std::hypot(relative,std::sqrt(2*inverse*budget));
        double limit=relative>=0?2*budget/(disc+relative):(disc-relative)/inverse;
        j=std::min(requested,limit);
    }
    if(!std::isfinite(j)||j<=0)return {};
    Vec p=n*j;
    double work=j*relative+.5*j*j*inverse;
    b.body.velocity+=p/b.body.mass;
    b.angularMomentum+=cross(offset,p);
    water.impulse(*sample,p*(-1.));
    return {j,std::max(0.,work)};
}
struct Joint3 {double swing{},spread{},bend{},feather{};};
using Stroke3=std::array<Joint3,4>;
inline Joint3 anatomical(Joint3 j,bool arm){
    return {std::clamp(j.swing,arm?-1.2:-.8,arm?2.8:1.1),std::clamp(j.spread,0.,arm?1.65:.65),
        std::clamp(j.bend,0.,arm?2.5:2.3),std::clamp(j.feather,-Pi/2,Pi/2)};
}
struct PaddlePose {Limb limb;Vec normal;};
inline PaddlePose paddle(const HumanDimensions& h,size_t i,Joint3 j){
    bool arm=i<2;double side=i%2?1.:-1.;
    Vec root{side*(arm?h.shoulderWidth:h.hipWidth)*.5,arm?.42:-.08,0};
    auto axis=[&](double a){return Vec{side*std::sin(j.spread),-std::cos(j.spread)*std::cos(a),-std::cos(j.spread)*std::sin(a)};};
    Vec u=axis(j.swing),v=axis(j.swing+(arm?j.bend:-j.bend));
    Vec joint=root+u*(arm?h.upperArm:h.thigh);
    Vec end=joint+v*(arm?h.forearm:h.shin);
    Vec across=unit(cross(v,{side,0,0}));if(length(across)<.5)across=unit(cross(v,{0,1,0}));
    Vec alternate=unit(cross(v,across));
    return {{root,joint,end},unit(across*std::cos(j.feather)+alternate*std::sin(j.feather))};
}
struct Swim3D {
    HumanDimensions dimensions;
    RigidSwimBody rigid;
    Stroke3 joints{};
    double positiveWork{};
    static constexpr double Power=450.;
    bool step(LocalWater& water,const Stroke3& desired,double dt=Step){
        if(!rigid.valid()||!std::isfinite(dt)||dt<=0||dt>Step)return false;
        for(auto j:desired)if(!std::isfinite(j.swing)||!std::isfinite(j.spread)||!std::isfinite(j.bend)||!std::isfinite(j.feather))return false;
        positiveWork=0;
        for(size_t i=0;i<4;++i){
            auto old=paddle(dimensions,i,joints[i]);
            auto target=anatomical(desired[i],i<2);auto& j=joints[i];
            double rate=(i<2?4.:3.)*dt;
            auto approach=[rate](double& a,double b){a+=std::clamp(b-a,-rate,rate);};
            approach(j.swing,target.swing);approach(j.spread,target.spread);approach(j.bend,target.bend);approach(j.feather,target.feather);
            auto now=paddle(dimensions,i,j);
            Vec offset=scalevr::rotate(rigid.orientation,now.limb.end);
            Vec sweep=scalevr::rotate(rigid.orientation,now.limb.end-old.limb.end)/dt;
            Vec normal=scalevr::rotate(rigid.orientation,now.normal);
            auto sample=water.sample(rigid.body.position+offset);if(!sample)continue;
            // Directional paddle: broadside resistance and edge-on resistance.
            // Inactive limbs still exert passive drag as the torso moves.
            double budget=length(sweep)>1e-7?Power*dt/4.:0.;
            auto component=[&](Vec axis,double area){
                auto fresh=water.sample(rigid.body.position+offset);if(!fresh)return;
                Vec relative=rigid.pointVelocity(offset)+sweep-fresh->velocity;
                double speed=dot(relative,axis);
                double requested=.5*water.density*1.1*area*speed*speed*rigid.body.submerged()*dt;
                auto r=pointImpulse(rigid,water,offset,axis*(speed>0?-1.:1.),requested,budget);
                budget=std::max(0.,budget-r.work);positiveWork+=r.work;
            };
            double area=i<2?.018:.025;
            component(normal,area);
            Vec tangent=unit(cross(normal,scalevr::rotate(rigid.orientation,now.limb.end-now.limb.joint)));
            if(length(tangent)>.5){component(tangent,area*.15);component(unit(cross(normal,tangent)),area*.15);}
        }
        dragImpulse(rigid.body,water,dt);
        hydrostatics(rigid.body,water,dt);
        return rigid.advance(dt);
    }
};
inline Vec angularMomentumWater(const LocalWater& water){
    Vec result{};
    for(int z=0;z<LocalWater::Side;++z)for(int y=0;y<LocalWater::Side;++y)for(int x=0;x<LocalWater::Side;++x){
        Vec at=water.origin+Vec{x+.5,y+.5,z+.5}*water.cellSize;
        result+=cross(at,water.velocity[LocalWater::index(x,y,z)]*water.cellMass);
    }
    return result;
}
}
