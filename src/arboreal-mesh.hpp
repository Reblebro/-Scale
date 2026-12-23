#pragma once
#include "render.hpp"
#include "arboreal-root-rounding.hpp"
#include "world.hpp"
#include <unordered_map>
#include <vector>

namespace arbor {
inline bool treeMaterial(int id){return id==Timber || id==Leaves;}
inline bool richFoliage(int foliage){return foliage>=3;}
inline bool denseFoliage(int foliage){return foliage>=4;}
inline int crownTier(int foliage){return denseFoliage(foliage)?4:richFoliage(foliage)?3:0;}

// The lower, overlapping fans are longer and broad. Outer extensions
// alternate smaller folded leaves around a thin shoot. Both are real
// opaque two-sided geometry; retain gaps and never sort or blend alpha.
inline void crownAccent(Geometry& target,Vec center,Vec n,Vec tangent,Vec bitangent,
                        Cell cell,int side,std::uint32_t seed){
    const std::uint32_t lobe=mix(std::uint32_t(CellHash{}(parent(cell,3)))+std::uint32_t(side)*1447u);
    if(lobe%5u==0 || seed%3u!=0)return;
    const double phase=double(seed&255u)*2.*Pi/256.;
    const Vec forward=tangent*std::cos(phase)+bitangent*std::sin(phase);
    const Vec span=unit(cross(n,forward));
    const auto leaf=[&](Vec at,Vec axis,double reach,double breadth,double fold,Color ink){
        const Vec rib=at+axis*(reach*.54)+n*fold;
        const Vec tip=at+axis*reach+n*(fold*.27);
        const Vec sideways=unit(cross(n,axis))*breadth;
        const Vec edge=at+axis*(reach*.39);
        const Vec a=edge-sideways,b=edge+sideways*.82;
        target.triangle(at,a,rib,Leaves,ink);
        target.triangle(a,tip,rib,Leaves,ink);
        target.triangle(tip,b,rib,Leaves,ink);
        target.triangle(b,at,rib,Leaves,ink);
    };
    const Vec foot=center-forward*.15-n*.025;
    const float tone=float((lobe>>8)&255u)/255.f;
    for(int k=0;k<3;++k){
        const double w=(k-1)*(.48+.10*tone);
        leaf(foot+forward*(k*.036),unit(forward+span*w+n*.54),
             .72+.23*tone+.055*k,(.157+.060*tone)*(1.-std::abs(w)*.25),.071,
             {.73f+.22f*tone,.91f+.15f*tone,.74f+.16f*tone});
    }
    if((seed>>13)%3u!=0)return;
    const Vec shoot=foot+forward*(1.00+.17*tone)+n*(.58+.16*tone);
    const Vec base=foot+forward*.22+n*.12;
    target.triangle(base-span*.014,base+span*.014,shoot,Leaves,{.66f,.82f,.58f});
    for(int k=0;k<4;++k){
        const double f=.35+.19*k,alternate=k%2?1.:-1.;
        leaf(base+(shoot-base)*f,unit(forward*.45+span*alternate+n*.17),
             .29+.13*tone-.029*k,.068-.009*k,.029,{.94f+.16f*tone,1.09f+.10f*tone,.84f+.16f*tone});
    }
}
// Sight-line-safe render geometry: only original timber owners with
// foliage ahead grow secondary and tertiary wood. Collision remains voxel
// authored. A small tapered ring gives each branch actual depth.
inline Vec crownSnap(Vec p){return Vec{std::floor(p.x*16384.+.5)/16384.,
    std::floor(p.y*16384.+.5)/16384.,std::floor(p.z*16384.+.5)/16384.};}
inline void crownBranchSegment(Geometry& wood,Vec a,Vec b,double ra,double rb){
    const Vec axis=unit(b-a),u=unit(cross(axis,std::abs(axis.y)>.8?Vec{1,0,0}:Vec{0,1,0}));
    const Vec v=cross(axis,u);
    for(int i=0;i<7;i++){
        const auto ring=[&](int n){const double t=n*2.*Pi/7.;return u*std::cos(t)+v*std::sin(t);};
        const Vec p=ring(i),q=ring(i+1);
        const Vec c=crownSnap(a+p*ra),d=crownSnap(a+q*ra),e=crownSnap(b+q*rb),f=crownSnap(b+p*rb);
        const auto first=wood.points.size();
        wood.triangle(c,d,e,Timber,{.77f,.68f,.55f});
        wood.triangle(c,e,f,Timber,{.77f,.68f,.55f});
        for(std::size_t j=first;j<wood.points.size();++j)wood.points[j].id+=.5f;
    }
}
template<class Sample>
void crownBranch(Geometry& wood,Cell p,Cell origin,Sample rawId){
    const std::uint32_t seed=mix(std::uint32_t(CellHash{}(p))^0x745db48u);
    if(seed%5u!=0)return;
    for(int i=0;i<4;i++){
        constexpr std::array lateral{Sides[0],Sides[1],Sides[4],Sides[5]};
        const Cell n=lateral[(i+seed%4u)%lateral.size()];
        if(rawId(p+n)!=Leaves||rawId(p+n+n)!=Leaves)continue;
        const Vec nrm=n.v(),side=cross(Vec{0,1,0},nrm);
        const double wind=(double((seed>>8)&255u)/255.-.5)*.39;
        const Vec base=(p-origin).v()+Vec{.5,.5,.5}+nrm*.20;
        const Vec elbow=base+nrm*.92+Vec{0,.14,0}+side*wind;
        const Vec tip=base+nrm*2.02+Vec{0,.41,0}+side*wind*1.8;
        crownBranchSegment(wood,base,elbow,.125,.075);
        crownBranchSegment(wood,elbow,tip,.075,.015);
        const double sign=(seed&1024u)?1.:-1.;
        const Vec fork=elbow+nrm*.54+side*sign*.42+Vec{0,.29,0};
        crownBranchSegment(wood,elbow,fork,.035,.008);
        break; // bounded to one three-segment assembly per owner
    }
}
// Crossed, folded leaves populate the exterior of the recessed crown.
// Face ownership and entropy come from the original world cells (not dual
// core vertices), so adjacent tiles agree even if a narrow leaf lobe is all cards.
inline void crownCluster(Geometry& cards,Geometry& tips,Vec center,Vec n,Vec tangent,Vec bitangent,
                         Cell cell,int side,std::uint32_t seed){
    const auto cluster=mix(std::uint32_t(CellHash{}(parent(cell,3)))+std::uint32_t(side)*1447u);
    if(seed%11u==0 || (cluster%7u==0&&seed%3u!=0))return;
    const auto random=[](std::uint32_t key,int oct){return double((key>>oct)&255u)/255.;};
    const double heading=random(seed,0)*2.*Pi;
    const Vec axis=tangent*std::cos(heading)+bitangent*std::sin(heading);
    const Vec across=unit(cross(n,axis));
    const bool large=cluster%5u<2u;
    const Vec foot=center+axis*(random(seed,8)-.5)*.68+across*(random(seed,16)-.5)*.60;
    // Binary sub-voxel grid keeps world-space float vertices and normals
    // identical when the same owner is emitted relative to another tile.

    const auto leaf=[&](Geometry& out,Vec stem,Vec along,double roll,double size,double width,Color tint,bool thin){
        const Vec sideAxis=unit(cross(n,along));
        const Vec top=unit(cross(along,sideAxis));
        const Vec widthAxis=sideAxis*std::cos(roll)+top*std::sin(roll);
        const Vec rib=crownSnap(stem+along*(size*.49)+n*(size*.11));
        const Vec end=crownSnap(stem+along*size+n*(size*.035));
        const Vec edge=stem+along*(size*.36);
        const Vec left=crownSnap(edge-widthAxis*width),right=crownSnap(edge+widthAxis*(.77+.22*std::abs(roll))*width);
        stem=crownSnap(stem);
        const auto start=out.points.size();
        out.triangle(stem,left,rib,Leaves,tint);out.triangle(left,end,rib,Leaves,tint);
        out.triangle(end,right,rib,Leaves,tint);out.triangle(right,stem,rib,Leaves,tint);
        if(thin)for(std::size_t i=start;i<out.points.size();++i)out.points[i].id+=.5f;
    };
    for(int i=0;i<6;++i){
        const auto k=mix(seed+std::uint32_t(i)*0x9e3779b9u);
        const double turn=(i*.37+random(k,0)*.17)*2.*Pi;
        const double roll=(random(k,8)-.5)*2.18;
        const double reach=(large?.53:.34)+.44*random(k,16);
        const Vec along=unit(axis*std::cos(turn)+across*std::sin(turn)+n*(.24+.56*random(k,24)));
        const auto stage=float(random(k,16));
        const Color ink{.72f+.30f*stage,.78f+.27f*stage,.64f+.35f*stage};
        const Vec stem=foot+axis*((i%3-1)*.18)+n*((i/3)*.24-.14+.12*random(k,8));
        leaf(cards,stem,along,roll,reach,reach*(.12+.13*random(k,0)),ink,i>=3);
    }
    // Outer spritz is a separate, distance-bounded detail stream. Smaller
    // tips point across the bigger blades rather than making one planar fan.
    if(seed%3u!=0)return;
    const Vec shoot=foot+axis*.49+n*.26;
    for(int i=0;i<3;++i){
        const double f=.3+i*.26,sign=i%2?-1.:1.;
        leaf(tips,foot+(shoot-foot)*f,unit(axis*.46+across*sign+n*(.12+i*.17)),
             sign*(.46+i*.22),.36+i*.09,.069+i*.014,{.96f,1.07f,.88f},true);
    }
}
// A broad, coherent archipelago of openings. Stretched in Y so openings
// connect through crown layers instead of forming tiny enclosed pinholes.
inline bool canopyWindow(Cell p){
    const Cell span{4,7,4};
    const Cell base{divFloor(p.x,span.x),divFloor(p.y,span.y),divFloor(p.z,span.z)};
    const auto ease=[](double t){return t*t*(3.-2.*t);};
    const double x=ease(double(p.x-base.x*span.x)/span.x);
    const double y=ease(double(p.y-base.y*span.y)/span.y);
    const double z=ease(double(p.z-base.z*span.z)/span.z);
    const auto layer=[&](int dz){
        const auto n=[&](int dx,int dy){
            return double(mix(std::uint32_t(CellHash{}(base+Cell{dx,dy,dz}))^0xc3a59ac3u)&65535u)/65535.;
        };
        return std::lerp(std::lerp(n(0,0),n(1,0),x),std::lerp(n(0,1),n(1,1),x),y);
    };
    return std::lerp(layer(0),layer(1),z)>.68;
}

// A dual mesh on the lattice of voxel centers. Only sign-changing edges emit
// a face; the four incident cubes share the same averaged crossing vertex.
// One owner (the solid sample) emits each face, even across chunk boundaries.
// This keeps the source matter editable without rendering every cube face.
template<class SampleTree,class RootRoof=NoRootRoof>
void mesh(Geometry& shell,Geometry& sprigs,Bounds bounds,SampleTree sample,bool detail,
          Geometry* rich=nullptr,bool denseCrown=false,const RootRoof& rootRoof={}){
    const bool dense=rich&&denseCrown;
    const int dualHalo=dense?ForestVisualStencilHalo-2:rich?2:1;
    const Cell halo{dualHalo,dualHalo,dualHalo};
    const Cell lo=bounds.lo-halo;
    const Cell dim=bounds.hi-bounds.lo+halo+halo;
    const auto index=[&](Cell p){p=p-lo;return (std::size_t(p.z)*dim.y+p.y)*dim.x+p.x;};
    const auto count=std::size_t(dim.x)*dim.y*dim.z;
    // Ultra alone gets the wider immutable neighbor stencil. Recess the
    // opaque core two cells while the leaf boughs own the original silhouette.
    const int rawHalo=dense?ForestVisualStencilHalo:1;
    const Cell rawLo=bounds.lo-Cell{rawHalo,rawHalo,rawHalo};
    const Cell rawDim=bounds.hi-bounds.lo+Cell{2*rawHalo,2*rawHalo,2*rawHalo};
    const auto rawIndex=[&](Cell p){p=p-rawLo;return (std::size_t(p.z)*rawDim.y+p.y)*rawDim.x+p.x;};
    std::vector<unsigned char> raw(dense?std::size_t(rawDim.x)*rawDim.y*rawDim.z:0);
    if(dense)for(int z=rawLo.z;z<rawLo.z+rawDim.z;++z)for(int y=rawLo.y;y<rawLo.y+rawDim.y;++y)
        for(int x=rawLo.x;x<rawLo.x+rawDim.x;++x){const Cell p{x,y,z};raw[rawIndex(p)]=sample(p);}
    const auto rawId=[&](Cell p){return raw[rawIndex(p)];};
    std::vector<unsigned char> matter(count);
    for(int z=lo.z;z<lo.z+dim.z;++z)for(int y=lo.y;y<lo.y+dim.y;++y)
        for(int x=lo.x;x<lo.x+dim.x;++x){
            const Cell p{x,y,z};const int m=dense?int(rawId(p)):int(sample(p));
            bool exposed=false;
            if(dense&&m==Leaves)for(Cell d:Sides)
                if(rawId(p+d)==Air || rawId(p+d*2)==Air){exposed=true;break;}
            matter[index(p)]=rich&&m==Leaves&&(exposed||canopyWindow(p))?Air:m;
        }
    const auto id=[&](Cell p){return matter[index(p)];};
    struct Dual {Vec p,n;double rootWeight=0.;bool ready=false;};
    std::vector<Dual> dual(count);
    const auto rawVertex=[&](Cell c)->Dual{
        auto& v=dual[index(c)];if(v.ready)return v;
        Vec sum{},normal{};int crossings=0;bool onlyTimber=true;
        for(int axis=0;axis<3;++axis){
            const int u=(axis+1)%3,w=(axis+2)%3;
            for(int a=0;a<2;++a)for(int b=0;b<2;++b){
                Cell from=c;from[u]+=a;from[w]+=b;Cell to=from;to[axis]++;
                const bool solid=id(from)!=Air,other=id(to)!=Air;
                if(solid==other)continue;
                Vec p=(from-bounds.lo).v()+Vec{.5,.5,.5};p[axis]+=.5;
                sum+=p;normal[axis]+=solid?1.0:-1.0;++crossings;
                onlyTimber&=id(solid?from:to)==Timber;
            }
        }
        if(crossings){
            v.p=sum/double(crossings);v.n=unit(normal);
            if(rich&&onlyTimber&&length(v.n)>1e-8){
                const Vec world=v.p+bounds.lo.v();
                if(const auto roof=rootRoof(world))v.rootWeight=dense?ultraRootSurfaceWeight(world,*roof):rootSurfaceWeight(world,*roof);
            }
        }
        v.ready=true;return v;
    };
    // One Jacobi step on the original dual-net neighbours. Restrict it
    // to a crossing on the shared cube face: merely nearby timber is not
    // guaranteed to be the same continuous piece of bark.
    std::unordered_map<std::size_t,Dual> refined;
    const auto connected=[&](Cell c,int side){
        const int axis=side/2,u=(axis+1)%3,w=(axis+2)%3;
        Cell face=c;if(side%2)face[axis]++;
        Cell a=face,b=face,d=face;a[u]++;b[w]++;d[u]++;d[w]++;
        const bool state=id(face)!=Air;
        return (id(a)!=Air)!=state||(id(b)!=Air)!=state||(id(d)!=Air)!=state;
    };
    const auto firstVertex=[&](Cell c)->Dual{
        Dual v=rawVertex(c);
        if(v.rootWeight<=0.)return v;
        const auto key=index(c);
        if(const auto i=refined.find(key);i!=refined.end())return i->second;
        Vec mean{},normal{};double total=0.;
        for(int side=0;side<6;++side){
            if(!connected(c,side))continue;
            const Dual edge=rawVertex(c+Sides[side]);
            const double weight=std::min(v.rootWeight,edge.rootWeight)*
                std::clamp((dot(v.n,edge.n)+.25)/1.25,0.,1.);
            mean+=edge.p*weight;normal+=edge.n*weight;total+=weight;
        }
        if(total>1e-8){
            const Vec delta=mean/total-v.p;
            // Move mostly normal to the surface, rather than slide root
            // endpoints. Clamp before subdivision; the world is not recut.
            const Vec move=(v.n*dot(delta,v.n)*.65+delta*.35)*(.77*v.rootWeight);
            const double cap=.28*v.rootWeight;
            const double distance=length(move);
            v.p+=move*(distance>cap?cap/distance:1.);
            const Vec blended=unit(v.n+normal*(.8*v.rootWeight/total));
            if(length(blended)>1e-8)v.n=blended;
        }
        refined.emplace(key,v);return v;
    };
    std::unordered_map<std::size_t,Dual> relaxed;
    const auto vertex=[&](Cell c)->Dual{
        const Dual first=firstVertex(c);
        if(!dense||first.rootWeight<=0.)return first;
        const auto key=index(c);
        if(const auto i=relaxed.find(key);i!=relaxed.end())return i->second;
        const Dual rawV=rawVertex(c);
        Dual v=first;
        Vec mean{},normal{};
        double total=0.;
        // The second ring takes the same topology-safe crossing path as
        // the first. All reads are from a previous pass, never traversal order.
        for(int side=0;side<6;++side){
            if(!connected(c,side))continue;
            const Dual edge=firstVertex(c+Sides[side]);
            const double weight=std::min(first.rootWeight,edge.rootWeight)*
                std::clamp((dot(first.n,edge.n)+.38)/1.38,0.,1.);
            mean+=edge.p*weight;normal+=edge.n*weight;total+=weight;
        }
        if(total>1e-8){
            const Vec delta=mean/total-v.p;
            const Vec offset=(v.p-rawV.p)+(v.n*dot(delta,v.n)*.64+delta*.36)*(.68*v.rootWeight);
            const double cap=.28*v.rootWeight,d=length(offset);
            v.p=rawV.p+offset*(d>cap?cap/d:1.);
            const Vec smoothed=unit(v.n+normal*(1.28*v.rootWeight/total));
            if(length(smoothed)>1e-8)v.n=smoothed;
        }
        // Binary sub-voxel coordinate makes later float narrowing agree
        // across split tile origins without touching unrefined trunk.
        v.p=crownSnap(v.p);
        relaxed.emplace(key,v);return v;
    };
    const auto triangle=[&](Dual a,Dual b,Dual c,int material,Vec face){
        const Vec geometric=unit(cross(b.p-a.p,c.p-a.p));
        if(length(geometric)<1e-8)return;
        if(dot(geometric,face)<0)std::swap(b,c);
        for(const auto& v:{a,b,c}){
            // Open-crown quality also uses a continuous shared bark
            // normal, removing the per-face step at the buttress shoulder.
            // Preserve the original lower quality vertex stream verbatim.
            const Vec n=rich&&material==Timber&&length(v.n)>1e-8?
                v.n:unit(v.n+face*.24);
            const Vec p=v.p;
            shell.points.push_back({float(p.x),float(p.y),float(p.z),float(n.x),float(n.y),float(n.z),
                float(p.x+p.z),float(p.y),float(material),1,1,1});
        }
    };
    const auto rootTriangle=[&](Dual a,Dual b,Dual c,int material,Vec face){
        if(!rich||material!=Timber||
           !(a.rootWeight+b.rootWeight+c.rootWeight>std::max({a.rootWeight,b.rootWeight,c.rootWeight}))){
            triangle(a,b,c,material,face);return;
        }
        const auto midpoint=[&](Dual u,Dual v){
            Vec p=rootEdgePoint(u.p,v.p,u.n,v.n,u.rootWeight,v.rootWeight);
            if(dense&&u.rootWeight>0.&&v.rootWeight>0.)p=crownSnap(p);
            return Dual{p,unit(u.n+v.n)};
        };
        const Dual ab=midpoint(a,b),bc=midpoint(b,c),ca=midpoint(c,a);
        triangle(a,ab,ca,material,face);triangle(ab,b,bc,material,face);
        triangle(ca,bc,c,material,face);triangle(ab,bc,ca,material,face);
    };
    for(int z=bounds.lo.z;z<bounds.hi.z;++z)for(int y=bounds.lo.y;y<bounds.hi.y;++y)
        for(int x=bounds.lo.x;x<bounds.hi.x;++x){
            const Cell p{x,y,z};
            if(dense&&detail&&rawId(p)==Leaves&&!canopyWindow(p)){
                for(int side=0;side<6;++side){
                    if(rawId(p+Sides[side])!=Air || canopyWindow(p+Sides[side]))continue;
                    const int axis=side/2;
                    const Vec n=Sides[side].v();
                    Vec tangent{};tangent[(axis+1)%3]=1;
                    Vec bitangent{};bitangent[(axis+2)%3]=1;
                    const Vec center=(p-bounds.lo).v()+Vec{.5,.5,.5}+n*.31;
                    crownCluster(sprigs,*rich,center,n,tangent,bitangent,p,side,
                                 std::uint32_t(CellHash{}(p+Sides[side]*97)));
                }
            }
            // Secondary wood requires the immutable wide Ultra stencil.
            if(dense&&detail&&rawId(p)==Timber)crownBranch(shell,p,bounds.lo,rawId);
            const int material=id(p);if(!material)continue;
            for(int side=0;side<6;++side){
                if(id(p+Sides[side]))continue;
                const int axis=side/2,u=(axis+1)%3,w=(axis+2)%3;
                Cell c=p;if(!(side%2))c[axis]--;c[u]--;c[w]--;
                Cell d=c,e=c,f=c;d[u]++;e[u]++;e[w]++;f[w]++;
                const auto a=vertex(c),b=vertex(d),q=vertex(e),r=vertex(f);
                const Vec n=Sides[side].v();
                rootTriangle(a,b,q,material,n);rootTriangle(a,q,r,material,n);
                // Small folded, double-sided leaves on a subset of exposed
                // crown faces. Actual silhouette detail, not a green texture.
                if(dense||!detail||material!=Leaves)continue;
                const auto key=CellHash{}(p+Sides[side]*97);
                if(!rich&&key%2!=0)continue;
                const Vec center=(a.p+b.p+q.p+r.p)/4.0;
                Vec tangent{};tangent[u]=1;Vec bitangent{};bitangent[w]=1;
                if(rich && !canopyWindow(p+Sides[side]))crownAccent(*rich,center,n,tangent,bitangent,p,side,std::uint32_t(key));
                if(key%2!=0 || (rich&&canopyWindow(p+Sides[side])))continue;
                for(int i=0;i<4;++i){
                    const auto k=mix(std::uint32_t(key)+i*0x9e3779b9u);
                    const double angle=(k&255)*2*Pi/256.0;
                    const Vec direction=tangent*std::cos(angle)+bitangent*std::sin(angle);
                    const Vec across=tangent*(-std::sin(angle))+bitangent*std::cos(angle);
                    const Vec root=center+direction*(.04+.09*i)-n*.025;
                    const double length=.36+double((k>>8)&255)/255.0*.38;
                    const Vec tip=root+direction*length+n*(length*.45);
                    const Vec mid=(root+tip)*.5+n*.07;
                    const Vec left=(root+tip)*.5+across*(length*.25);
                    const Vec right=(root+tip)*.5-across*(length*.25);
                    const float variant=float((k>>16)&255)/255.0f;
                    const Color color{.84f+.34f*variant,.93f+.20f*variant,.78f+.22f*variant};
                    for(const auto& t:std::array<std::array<Vec,3>,4>{{{root,left,mid},{left,tip,mid},{tip,right,mid},{right,root,mid}}}){
                        sprigs.triangle(t[0],t[1],t[2],Leaves,color);
                        // The leaf draw is two-sided with a flipped back-face
                        // normal in the shader. Do not upload a duplicate face.
                    }
                }
            }
        }
}
}
