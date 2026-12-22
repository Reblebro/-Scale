#pragma once
#include "vr-water-cut-geometry.hpp"
#include "leviathan-native-wet.hpp"
#include <algorithm>
#include <limits>
#include <optional>
#include <span>

namespace leviathan::cutcell {
// Standalone lab. The runtime remains on the full-cell canonical domain.
// Every geometry is a fresh immutable snapshot, not a cache across edits.
enum class Boundary : unsigned char { Closed, Open, LateralWall, Surface, NumericalShell };
enum class SurfaceMode { RigidLid, DynamicAtmospheric };
struct CutFaceGeometry {
    static constexpr int S=LocalWater::Side,N=LocalWater::Count;
    using Scalar=std::array<double,N>;
    using Values=std::array<Scalar,3>;
    bool valid{};
    Vec origin{};
    double h{},density{},cellMass{};
    const scalevr::LabWorld* source{};
    std::array<double,5> footprint{};
    std::array<std::uint64_t,scalevr::WorldPageCount> generation{};
    std::uint64_t loadGeneration{};
    bool operator==(const CutFaceGeometry&)const=default;
    Scalar cellVolume{},freeSurfaceArea{};
    std::array<std::array<double,6>,N> traceArea{};
    Values apertureArea{},dualVolume{},dualMass{};
    std::array<std::array<Boundary,N>,3> boundary{};
    static int next(int i,int a){
        const int stride=a==0?1:a==1?S:S*S;
        return (i/stride)%S==S-1?-1:i+stride;
    }
    static Vec position(int i,double h,Vec origin){
        return origin+Vec{(i%S)*h,(i/S%S)*h,(i/(S*S))*h};
    }
};
inline CutFaceGeometry measure(const scalevr::LabWorld& world,const scalevr::WetFootprint& footprint,
                               const LocalWater& water,Vec offset={}){
    using G=CutFaceGeometry;
    G g;
    if(!water.validMetadata()||!finite(offset))return {};
    const double h=water.cellSize;
    g.h=h;g.origin=water.origin+offset;g.density=water.density;g.cellMass=water.cellMass;
    if(!std::isfinite(g.density)||g.density<=0)return {};
    g.source=&world;
    g.footprint={footprint.minX,footprint.maxX,footprint.minZ,footprint.maxZ,footprint.surface};
    g.generation=world.pageGeneration;g.loadGeneration=world.loadGeneration;
    const auto grid=scalevr::measureWetGrid(world,footprint,water,offset);
    if(!grid.valid)return {};
    for(int i=0;i<G::N;++i){
        g.cellVolume[i]=grid.cells[i].volume;
        g.traceArea[i]=grid.cells[i].face;
        const int y=i/G::S%G::S;
        Vec lo=G::position(i,h,g.origin),hi=lo+Vec{h,h,h};
        if(g.cellVolume[i]>0.&&lo.y<footprint.surface&&g.origin.y+(y+1)*h>=footprint.surface){
            hi.y=footprint.surface;
            const auto top=scalevr::measureWetBox(world,footprint,{lo,hi});
            if(!top.valid)return {};
            g.freeSurfaceArea[i]=top.face[3];
        }
    }
    for(int i=0;i<G::N;++i)for(int a=0;a<3;++a){
        const int j=G::next(i,a);
        const double area=grid.cells[i].face[2*a+1];
        if(j>=0&&std::abs(area-grid.cells[j].face[2*a])>1e-10*h*h)return {};
        if(area<=0.)continue;
        Vec lo=G::position(i,h,g.origin),hi=lo+Vec{h,h,h};
        const double plane=g.origin[a]+((i/(a==0?1:a==1?G::S:G::S*G::S))%G::S+1)*h;
        if(a==1&&std::abs(plane-footprint.surface)<=1e-12*h)
            g.boundary[a][i]=Boundary::Surface;
        else if((a==0&&(std::abs(plane-footprint.minX)<=1e-12*h||std::abs(plane-footprint.maxX)<=1e-12*h))||
                (a==2&&(std::abs(plane-footprint.minZ)<=1e-12*h||std::abs(plane-footprint.maxZ)<=1e-12*h)))
            g.boundary[a][i]=Boundary::LateralWall;
        else if(j<0)g.boundary[a][i]=Boundary::NumericalShell;
        else if(g.cellVolume[i]>0.&&g.cellVolume[j]>0.)g.boundary[a][i]=Boundary::Open;
        if(g.boundary[a][i]==Boundary::Closed)continue;
        g.apertureArea[a][i]=area;
        // Only two-sided internal faces are inertial degrees of freedom.
        if(g.boundary[a][i]!=Boundary::Open)continue;
        lo[a]=plane-.5*h; hi[a]=plane+.5*h;
        const auto dual=scalevr::measureWetBox(world,footprint,{lo,hi});
        if(!dual.valid||dual.volume<=0.)return {};
        g.dualVolume[a][i]=dual.volume;
        g.dualMass[a][i]=g.density*dual.volume;
        if(!std::isfinite(g.dualMass[a][i]))return {};
    }
    g.valid=true;return g;
}

class Pressure {
public:
    using G=CutFaceGeometry;
    using Scalar=G::Scalar;
    using Field=std::array<Vec,G::N>;
    enum class Failure { None, InvalidGeometry, InvalidInput, UnsupportedMovingSurface, Convergence, Energy };
    struct Report {
        bool accepted{};Failure failure=Failure::InvalidGeometry;
        int iterations{};
        double before{},after{},energyBefore{},energyAfter{};
        Vec fluidPressureImpulse{},wallReaction{};
    };
    static std::optional<Pressure> build(const G& g){
        if(!g.valid||!std::isfinite(g.h)||g.h<=0||!finite(g.origin)||
           !std::isfinite(g.density)||g.density<=0)return {};
        Pressure out;
        out.geometry_=g;
        const double cap=g.h*g.h*g.h,area=g.h*g.h;
        if(!std::isfinite(cap)||cap<=0.)return {};
        for(int i=0;i<G::N;++i){
            const double v=g.cellVolume[i];
            if(!std::isfinite(v)||v<0.||v>cap*(1.+1e-10)||
               !std::isfinite(g.freeSurfaceArea[i])||g.freeSurfaceArea[i]<0.||g.freeSurfaceArea[i]>area*(1.+1e-10))return {};
            for(double trace:g.traceArea[i])
                if(!std::isfinite(trace)||trace<0.||trace>area*(1.+1e-10))return {};
            out.root_[i]=std::sqrt(v);
        }
        for(int i=0;i<G::N;++i)for(int a=0;a<3;++a){
            const auto A=g.apertureArea[a][i],m=g.dualMass[a][i],v=g.dualVolume[a][i];
            const auto bc=g.boundary[a][i];
            if(!std::isfinite(A)||A<0||A>area*(1.+1e-10)||!std::isfinite(m)||m<0||
               !std::isfinite(v)||v<0||v>cap*(1.+1e-10))return {};
            if(bc!=Boundary::Open){
                if(m!=0.||v!=0.||(bc==Boundary::Closed&&A!=0.))return {};
                continue;
            }
            const int j=G::next(i,a);
            if(A<=0.||m<=0.||v<=0.||j<0||out.root_[i]<=0.||out.root_[j]<=0.||
               std::abs(m-g.density*v)>1e-12*m)return {};
            const double c=A*A/m;
            if(!std::isfinite(c)||c<=0.)return {};
            out.faces_[out.count_++]={i,j,a,A,m,c};
            out.diagonal_[i]+=c/g.cellVolume[i];out.diagonal_[j]+=c/g.cellVolume[j];
            if(!std::isfinite(out.diagonal_[i])||!std::isfinite(out.diagonal_[j]))return {};
        }
        return out;
    }
    const G& geometry()const{return geometry_;}
    struct Face { int i,j,a;double area,mass,coefficient; };
    auto faces()const{ return std::span<const Face>(faces_.data(),count_); }
    Scalar divergence(const Field& u)const{
        Scalar d{};
        for(const auto& f:faces()){
            const double q=f.area*u[f.i][f.a];
            d[f.i]+=q; d[f.j]-=q;
        }
        for(int i=0;i<G::N;++i)if(root_[i]>0.)d[i]/=geometry_.cellVolume[i];
        return d;
    }
    Scalar apply(const Scalar& p,double dt)const{
        Scalar result{};
        for(const auto& f:faces()){
            const double change=dt*f.coefficient*(p[f.i]-p[f.j]);
            result[f.i]+=change;result[f.j]-=change;
        }
        for(int i=0;i<G::N;++i)if(root_[i]>0.)result[i]/=geometry_.cellVolume[i];
        return result;
    }
    static double inner(const Scalar& a,const Scalar& b){
        double value=0.;for(int i=0;i<G::N;++i)value+=a[i]*b[i];return value;
    }
    double energy(const Field& u)const{
        double e=0.;
        for(const auto& f:faces())e+=.5*f.mass*u[f.i][f.a]*u[f.i][f.a];
        return e;
    }
    Report project(Field& u,double dt,SurfaceMode mode=SurfaceMode::RigidLid,
                   int limit=256,double tolerance=1e-9)const{
        Report r;
        // An atmospheric pressure boundary needs interface advancement.
        // Refuse it here instead of leaking through a static wet surface.
        if(mode==SurfaceMode::DynamicAtmospheric){r.failure=Failure::UnsupportedMovingSurface;return r;}
        r.failure=Failure::InvalidInput;
        if(!std::isfinite(dt)||dt<=0.||!std::isfinite(tolerance)||tolerance<=0.||limit<1||limit>1024)return r;
        for(int i=0;i<G::N;++i){
            if(!finite(u[i]))return r;
            for(int a=0;a<3;++a)if(geometry_.boundary[a][i]!=Boundary::Open&&u[i][a]!=0.)return r;
        }
        r.energyBefore=energy(u);
        if(!std::isfinite(r.energyBefore))return r;
        Scalar x{},res=divergence(u),z{},direction{};
        const auto maxAbs=[](const Scalar& q){double m=0.;for(double a:q){
            if(!std::isfinite(a))return std::numeric_limits<double>::infinity();
            m=std::max(m,std::abs(a));
        }return m;};
        r.before=maxAbs(res);
        if(!std::isfinite(r.before))return r;
        for(int i=0;i<G::N;++i){
            res[i]*=-root_[i];
            if(diagonal_[i]>0.)z[i]=(res[i]/diagonal_[i])/dt;
        }
        direction=z;
        double rho=inner(res,z);
        const auto residual=[&](){
            double m=0.;
            for(int i=0;i<G::N;++i)if(root_[i]>0.)m=std::max(m,std::abs(res[i]/root_[i]));
            return m;
        };
        r.failure=Failure::Convergence;
        for(int k=0;k<limit&&residual()>tolerance*.25;++k){
            Scalar ax{};
            for(const auto& f:faces()){
                const double w=dt*f.coefficient*(direction[f.i]/root_[f.i]-direction[f.j]/root_[f.j]);
                ax[f.i]+=w/root_[f.i];ax[f.j]-=w/root_[f.j];
            }
            const double denom=inner(direction,ax);
            if(!std::isfinite(denom)||denom<=0.||!std::isfinite(rho)||rho<=0.)return r;
            const double alpha=rho/denom;
            for(int i=0;i<G::N;++i){
                x[i]+=alpha*direction[i];res[i]-=alpha*ax[i];
                if(diagonal_[i]>0.)z[i]=(res[i]/diagonal_[i])/dt;
            }
            ++r.iterations;
            if(residual()<=tolerance*.25)break;
            const double next=inner(res,z);
            if(!std::isfinite(next)||next<=0.)return r;
            for(int i=0;i<G::N;++i)direction[i]=z[i]+next/rho*direction[i];
            rho=next;
        }
        auto trial=u;
        for(const auto& f:faces()){
            const double impulse=dt*f.area*(x[f.i]/root_[f.i]-x[f.j]/root_[f.j]);
            trial[f.i][f.a]+=impulse/f.mass;
            r.fluidPressureImpulse[f.a]+=f.mass*(trial[f.i][f.a]-u[f.i][f.a]);
        }
        r.after=maxAbs(divergence(trial));
        if(r.after>tolerance||!finite(r.fluidPressureImpulse))return r;
        r.energyAfter=energy(trial);
        r.failure=Failure::Energy;
        if(!std::isfinite(r.energyAfter)||r.energyAfter>r.energyBefore+1e-12*std::max(1.,r.energyBefore))return r;
        // This resultant belongs to the external rigid geometry constraint.
        // Interior oriented pressure forces are shared equal/opposite.
        r.wallReaction=r.fluidPressureImpulse*(-1.);
        u=trial;r.accepted=true;r.failure=Failure::None;return r;
    }
private:
    G geometry_{};
    Scalar root_{},diagonal_{};
    std::array<Face,3*G::N> faces_{};
    int count_{};
};
// Material mass lives in the exact primal volumes while velocity and
// momentum use the same inertial dual volumes as pressure. The boundary
// of each volume is static for this rigid-lid reference experiment.
class Transport {
public:
    using G=CutFaceGeometry;
    using Field=Pressure::Field;
    struct State {
        Field velocity{};
        G::Scalar mass{};
        bool operator==(const State&)const=default;
    };
    struct Totals { double mass{},kinetic{};Vec momentum{},angular{}; };
    enum class Failure { None, InvalidInput, SubstepBudget, Positivity, Conservation };
    struct Report {
        bool accepted{};
        Failure failure=Failure::InvalidInput;
        int substeps{};
        double maxCfl{},advancedSeconds{};
        Totals before{},after{};
    };
    static State still(const Pressure& pressure){
        State out;
        const auto& g=pressure.geometry();
        for(int i=0;i<G::N;++i)out.mass[i]=g.density*g.cellVolume[i];
        return out;
    }
    static Vec faceCenter(const G& g,int i,int axis){
        auto r=G::position(i,g.h,g.origin)+Vec{.5*g.h,.5*g.h,.5*g.h};
        r[axis]+=.5*g.h;return r;
    }
    static Totals totals(const Pressure& op,const State& s){
        Totals t;
        for(double m:s.mass)t.mass+=m;
        for(const auto& f:op.faces()){
            Vec p{};p[f.a]=f.mass*s.velocity[f.i][f.a];t.momentum+=p;
            t.angular+=cross(faceCenter(op.geometry(),f.i,f.a)-op.geometry().origin,p);
            t.kinetic+=.5*p[f.a]*s.velocity[f.i][f.a];
        }
        return t;
    }
    static Report advance(const Pressure& op,State& live,double dt,int limit=128){
        Report report;
        if(!std::isfinite(dt)||dt<=0.||limit<1||limit>4096)return report;
        const auto& g=op.geometry();
        for(int i=0;i<G::N;++i){
            if(!finite(live.velocity[i])||length(live.velocity[i])>1000.||
               !std::isfinite(live.mass[i])||
               (g.cellVolume[i]>0.?live.mass[i]<=0.:live.mass[i]!=0.))return report;
            for(int a=0;a<3;++a)if(g.boundary[a][i]!=Boundary::Open&&live.velocity[i][a]!=0.)return report;
        }
        auto trial=live;
        report.before=totals(op,trial);
        double remaining=dt;
        constexpr double maxCfl=.35;
        while(remaining>0.){
            if(report.substeps==limit){report.failure=Failure::SubstepBudget;return report;}
            Field flux{},force{},dualRate{};
            G::Scalar volumeOut{},massRate{};
            for(const auto& f:op.faces()){
                const double q=f.area*trial.velocity[f.i][f.a];
                flux[f.i][f.a]=q;
                const int donor=q>=0.?f.i:f.j;
                volumeOut[donor]+=std::abs(q);
                const double transported=q*(trial.mass[donor]/g.cellVolume[donor]);
                massRate[f.i]-=transported;massRate[f.j]+=transported;
            }
            const auto open=[&](int i,int a){ return i>=0&&g.boundary[a][i]==Boundary::Open; };
            const auto transfer=[&](int i,int j,int a,double impulseRate,double rate){
                force[i][a]-=impulseRate;force[j][a]+=impulseRate;
                dualRate[i][a]+=rate;dualRate[j][a]+=rate;
            };
            for(const auto& f:op.faces()){
                const int i=f.i,j=f.j,a=f.a;
                if(open(j,a)){
                    // Same-component exchange along its own axis has no
                    // torque. Interpolate volume flux at the dual face.
                    const double q=.5*(flux[i][a]+flux[j][a]);
                    transfer(i,j,a,g.density*q*trial.velocity[q>=0.?i:j][a],g.density*std::abs(q));
                }
                for(int b=a+1;b<3;++b){
                    const int k=G::next(i,b);
                    if(!open(i,b)||!open(j,b)||!open(k,a))continue;
                    // Shear at a shared edge uses one symmetric stress.
                    // The two momentum exchanges exert opposite torques.
                    // No borrowing from a missing component stencil.
                    const double qb=.5*(flux[i][b]+flux[j][b]);
                    const double qa=.5*(flux[i][a]+flux[k][a]);
                    const double st=.5*g.density*(qb*trial.velocity[qb>=0.?i:k][a]+
                                                    qa*trial.velocity[qa>=0.?i:j][b]);
                    const double rate=.5*g.density*(std::abs(qa)+std::abs(qb));
                    transfer(i,k,a,st,rate);transfer(i,j,b,st,rate);
                }
            }
            double freq=0.;
            for(int i=0;i<G::N;++i)if(g.cellVolume[i]>0.)freq=std::max(freq,volumeOut[i]/g.cellVolume[i]);
            for(const auto& f:op.faces())freq=std::max(freq,dualRate[f.i][f.a]/f.mass);
            if(!std::isfinite(freq)){report.failure=Failure::Positivity;return report;}
            const double step=freq>0.?std::min(remaining,maxCfl/freq):remaining;
            if(step<=0.||remaining-step==remaining){report.failure=Failure::SubstepBudget;return report;}
            report.maxCfl=std::max(report.maxCfl,step*freq);
            for(int i=0;i<G::N;++i)if(g.cellVolume[i]>0.){
                trial.mass[i]+=step*massRate[i];
                if(!std::isfinite(trial.mass[i])||trial.mass[i]<=0.){report.failure=Failure::Positivity;return report;}
            }
            for(const auto& f:op.faces()){
                double& u=trial.velocity[f.i][f.a];
                u+=step*(force[f.i][f.a]/f.mass);
                if(!std::isfinite(u)||std::abs(u)>1000.){report.failure=Failure::Positivity;return report;}
            }
            remaining-=step;++report.substeps;
        }
        report.after=totals(op,trial);
        // Cauchy bounds the magnitude before cancellation when the net
        // conserved quantities are near zero.
        double dualMass=0.;for(const auto& f:op.faces())dualMass+=f.mass;
        const double scale=std::sqrt(2.*std::max(report.before.kinetic,report.after.kinetic))*std::sqrt(dualMass);
        const double radius=std::sqrt(3.)*G::S*g.h;
        if(!std::isfinite(report.after.mass)||!std::isfinite(report.after.kinetic)||!std::isfinite(scale)||
           !finite(report.after.momentum)||!finite(report.after.angular)||
           std::abs(report.after.mass-report.before.mass)>1e-11*std::max(1.,report.before.mass)||
           length(report.after.momentum-report.before.momentum)>1e-11*std::max(1.,scale)||
           length(report.after.angular-report.before.angular)>1e-11*std::max(1.,scale*radius)){
            report.failure=Failure::Conservation;return report;
        }
        live=trial;report.accepted=true;report.failure=Failure::None;report.advancedSeconds=dt;return report;
    }
};
// Standalone coupling witness. No finite-volume forces are published to the
// real-time full-cell scene. Stencils are shared by sample, mass and reaction.
class ActorTick {
public:
    using G=CutFaceGeometry;
    struct Stencil {
        std::array<std::array<int,8>,3> index{};
        std::array<std::array<double,8>,3> weight{};
    };
    static std::optional<Stencil> stencil(const G& g,Vec p){
        if(!finite(p))return {};
        Stencil support;
        for(int a=0;a<3;++a){
            Vec q=(p-g.origin)/g.h-Vec{.5,.5,.5};q[a]-=.5;
            if(!finite(q)||q.x<0.||q.y<0.||q.z<0.||
               q.x>=G::S-1||q.y>=G::S-1||q.z>=G::S-1)return {};
            const int x=int(q.x),y=int(q.y),z=int(q.z);
            for(int k=0;k<8;++k){
                const int dx=k&1,dy=(k>>1)&1,dz=(k>>2)&1;
                const int i=LocalWater::index(x+dx,y+dy,z+dz);
                if(g.boundary[a][i]!=Boundary::Open||g.apertureArea[a][i]<=0.||g.dualMass[a][i]<=0.)return {};
                const auto weight=[](int d,double f){return d?f:1.-f;};
                support.index[a][k]=i;
                support.weight[a][k]=weight(dx,q.x-x)*weight(dy,q.y-y)*weight(dz,q.z-z);
            }
        }
        return support;
    }
    // Conservative union of all component stencils intersecting the
    // swept center AABB, not just the endpoints or a fixed-step sample.
    static bool swept(const G& g,Vec from,Vec to,const scalevr::LabWorld* world=nullptr,bool palm=false){
        if(!finite(from)||!finite(to)||!std::isfinite(g.h)||g.h<=0.)return false;
        const Vec lo{std::min(from.x,to.x),std::min(from.y,to.y),std::min(from.z,to.z)};
        const Vec hi{std::max(from.x,to.x),std::max(from.y,to.y),std::max(from.z,to.z)};
        if(world){
            const auto& w=g.footprint;
            const scalevr::WetFootprint wet{w[0],w[1],w[2],w[3],w[4]};
            const Vec radius=palm?Vec{.05,.05,.05}:Vec{};
            const auto clearance=scalevr::wetClearance(*world,wet,{lo-radius,hi+radius});
            if(!clearance.valid||!clearance.insideFootprint||!clearance.aboveBed||
               !clearance.clearConstruction||hi.y>wet.surface)return false;
            if(palm){
                const auto immersion=scalevr::measureWetBox(*world,wet,{to-radius,to+radius});
                if(!immersion.valid||immersion.volume<=0.)return false;
            }
        }
        for(int a=0;a<3;++a){
            Vec q0=(lo-g.origin)/g.h-Vec{.5,.5,.5},q1=(hi-g.origin)/g.h-Vec{.5,.5,.5};
            q0[a]-=.5;q1[a]-=.5;
            std::array<int,3> first{},last{};
            for(int d=0;d<3;++d){
                if(!std::isfinite(q0[d])||!std::isfinite(q1[d])||q0[d]<0.||q1[d]>=G::S-1)return false;
                first[d]=int(q0[d]);last[d]=int(q1[d])+1;
            }
            for(int z=first[2];z<=last[2];++z)for(int y=first[1];y<=last[1];++y)for(int x=first[0];x<=last[0];++x){
                const int i=LocalWater::index(x,y,z);
                if(g.boundary[a][i]!=Boundary::Open||g.apertureArea[a][i]<=0.||g.dualMass[a][i]<=0.)return false;
            }
        }
        return true;
    }
    enum class Kind : unsigned { HumanSection, Palm, Fish, Hull };
    struct Load { unsigned actor{};Kind kind{};Vec from{},to{};double gain{}; };
    struct Sections {
        std::array<Load,HumanVolume.size()> loads{};
        unsigned count{},wet{},excluded{};
    };
    static Sections human(const G& g,const scalevr::LabWorld& world,const RigidSwimBody& human,unsigned actor){
        Sections out;
        if(g.source!=&world||!human.valid())return out;
        for(auto s:HumanVolume){
            const Vec at=human.body.position+scalevr::rotate(human.orientation,{0,s.y,0});
            if(at.x<g.footprint[0]||at.x>g.footprint[1]||at.z<g.footprint[2]||at.z>g.footprint[3])continue;
            const double wet=s.fraction*canonicalSectionWet(world,at,s.radius,g.footprint[4]);
            if(wet<=1e-8)continue;
            ++out.wet;
            if(!stencil(g,at)){++out.excluded;continue;}
            out.loads[out.count++]={actor,Kind::HumanSection,at,at,wet*.32};
        }
        return out;
    }
    struct State {
        explicit State(const Pressure& op):water(Transport::still(op)),initialGeometry_(op.geometry()){}
        Transport::State water;
        std::array<RigidSwimBody,4> actors{};
        unsigned activeActors{};
        std::uint64_t ticks{};
    private:
        G initialGeometry_;
        friend class ActorTick;
    };
    enum class Failure { None,GeometryChanged,InvalidInput,Impulse,Pressure,Transport,Pose,Ledger };
    struct Report {
        bool accepted{};
        Failure failure=Failure::InvalidInput;
        std::array<unsigned,4> loads{},excluded{};
        Transport::Totals before{},after{};
        Vec wallReaction{},wallTorque{};
        double linearResidual{},angularResidual{};
        int pressureIterations{},transportSubsteps{};
    };
    static Report advance(const Pressure& op,State& live,std::span<const Load> loads,
                          const scalevr::LabWorld* world=nullptr,int transportLimit=128,int pressureLimit=256){
        Report r;
        const auto& g=op.geometry();
        if(!(live.initialGeometry_==g)||g.source!=world||
           (world&&(g.generation!=world->pageGeneration||g.loadGeneration!=world->loadGeneration))){
            r.failure=Failure::GeometryChanged; return r;
        }
        if(live.activeActors>live.actors.size()||loads.size()>64||live.ticks==std::numeric_limits<std::uint64_t>::max())return r;
        auto field=live.water;
        auto actors=live.actors;
        for(unsigned i=0;i<live.activeActors;++i)if(!actors[i].valid())return r;
        for(int i=0;i<G::N;++i)if(!finite(field.velocity[i]))return r;
        const auto total=[&](){
            auto t=Transport::totals(op,field);
            for(unsigned i=0;i<live.activeActors;++i){
                const auto& a=actors[i];
                const Vec p=a.body.velocity*a.body.mass;
                t.momentum+=p;t.angular+=a.angularMomentum+cross(a.body.position-g.origin,p);
                t.kinetic+=a.energy();
            }
            return t;
        };
        r.before=total();
        if(!std::isfinite(r.before.kinetic)||!finite(r.before.momentum)||!finite(r.before.angular))return r;
        for(const auto& load:loads){
            const unsigned kind=unsigned(load.kind);
            const double travel=length(load.to-load.from);
            if(load.actor>=live.activeActors||kind>=r.loads.size()||!finite(load.from)||!finite(load.to)||
               !std::isfinite(travel)||travel>4.*g.h||!std::isfinite(load.gain)||load.gain<0.||load.gain>1.)return r;
            if(!swept(g,load.from,load.to,world,load.kind==Kind::Palm)){
                ++r.excluded[kind];continue;
            }
            // Pair passive drag and its fluid reaction at the midpoint
            // only after certifying the entire center sweep.
            const Vec point=(load.from+load.to)*.5;
            const auto support=stencil(g,point);
            if(!support){++r.excluded[kind];continue;}
            auto& body=actors[load.actor];
            const Vec lever=point-body.body.position;
            r.failure=Failure::Impulse;
            for(int a=0;a<3;++a){
                Vec axis{};axis[a]=1.;
                const Vec torque=cross(lever,axis);
                double speed=body.pointVelocity(lever)[a];
                double invMass=1./body.body.mass+dot(torque,body.inverseInertia(torque));
                for(int k=0;k<8;++k){
                    const int j=support->index[a][k];const double w=support->weight[a][k];
                    speed-=w*field.velocity[j][a];invMass+=w*w/g.dualMass[a][j];
                }
                if(!std::isfinite(invMass)||invMass<=0.||!std::isfinite(speed))return r;
                const double impulse=-load.gain*speed/invMass;
                body.body.velocity[a]+=impulse/body.body.mass;
                body.angularMomentum+=torque*impulse;
                for(int k=0;k<8;++k){
                    const int j=support->index[a][k];
                    field.velocity[j][a]-=support->weight[a][k]*impulse/g.dualMass[a][j];
                }
            }
            ++r.loads[kind];
        }
        const auto project=[&](){
            const auto p0=Transport::totals(op,field);
            const auto p=op.project(field.velocity,Step,SurfaceMode::RigidLid,pressureLimit);
            if(!p.accepted)return false;
            r.pressureIterations+=p.iterations;
            r.wallReaction+=p.wallReaction;
            r.wallTorque+=p0.angular-Transport::totals(op,field).angular;
            return true;
        };
        r.failure=Failure::Pressure;
        if(!project())return r;
        r.failure=Failure::Transport;
        const auto transport=Transport::advance(op,field,Step,transportLimit);
        if(!transport.accepted)return r;
        r.transportSubsteps=transport.substeps;
        r.failure=Failure::Pressure;
        if(!project())return r;
        r.failure=Failure::Pose;
        for(unsigned i=0;i<live.activeActors;++i)if(!actors[i].advance(Step))return r;
        r.failure=Failure::Ledger;
        r.after=total();
        r.linearResidual=length(r.after.momentum+r.wallReaction-r.before.momentum);
        r.angularResidual=length(r.after.angular+r.wallTorque-r.before.angular);
        if(!std::isfinite(r.after.kinetic)||!std::isfinite(r.linearResidual)||!std::isfinite(r.angularResidual)||
           std::abs(r.after.mass-r.before.mass)>1e-10*std::max(1.,r.before.mass)||
           r.after.kinetic>r.before.kinetic+1e-9*std::max(1.,r.before.kinetic)||
           r.linearResidual>1e-9*std::max(1.,length(r.before.momentum))||
           r.angularResidual>1e-9*std::max(1.,length(r.before.angular)))return r;
        live.water=field;live.actors=actors;++live.ticks;r.accepted=true;r.failure=Failure::None;return r;
    }
};
}
