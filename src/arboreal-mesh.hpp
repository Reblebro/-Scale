#pragma once
#include "render.hpp"
#include "world.hpp"
#include <vector>

namespace arbor {
inline bool treeMaterial(int id){return id==Timber || id==Leaves;}
struct NoGround { std::optional<double> operator()(Vec) const{return {}; } };
inline bool richFoliage(int foliage){return foliage>=3;}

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
template<class Ground>
inline void rootAccent(Geometry& target,Cell cell,Cell origin,Vec n,Vec center,
                       std::uint32_t entropy,const Ground& ground){
    // Low, rounded ridges, not tall disconnected stakes. Check real
    // support at every station and sink the inner end into the trunk.
    if(entropy%3u==0)return;
    const Vec anchorWorld=cell.v()+Vec{.5,0,.5};
    const auto atGround=ground(anchorWorld);
    if(!atGround||!std::isfinite(*atGround)||*atGround<cell.y||*atGround>=cell.y+1.)return;
    const Vec tangent{n.z,0,-n.x};
    const double reach=.52+double(entropy&31u)*.009;
    const double bend=(double((entropy>>8)&31u)/31.-.5)*.28;
    const double spread=.14+double((entropy>>7)&7u)*.009;
    const double height=.18+double((entropy>>16)&15u)*.008;
    std::array<std::array<Vec,3>,4> rings{};
    for(int i=0;i<4;++i){
        const double f=double(i)/3.;
        Vec p=origin.v()+center+n*std::lerp(-.28,reach,f)+tangent*(bend*f*f);
        const auto support=ground(p);
        if(!support||!std::isfinite(*support)||std::abs(*atGround-*support)>.43)return;
        p.y=*support-origin.y+.008;
        p.x-=origin.x;p.z-=origin.z;
        const double halfWidth=spread*std::lerp(1.,.09,f);
        rings[i]={p-tangent*halfWidth,p+Vec{0,height*(1.-f)*(1.-f)+.012,0},p+tangent*halfWidth};
    }
    const Color ink{.92f,.85f,.76f};
    for(int i=0;i<3;++i){
        // Shallow connected facets follow the ground instead of protruding
        // as vertical triangles around the existing natural buttress.
        for(int side=0;side<2;++side){
            const auto& a=rings[i];const auto& b=rings[i+1];
            target.triangle(a[side],b[side],b[side+1],Timber,ink);
            target.triangle(a[side],b[side+1],a[side+1],Timber,ink);
        }
    }
}

// A dual mesh on the lattice of voxel centers. Only sign-changing edges emit
// a face; the four incident cubes share the same averaged crossing vertex.
// One owner (the solid sample) emits each face, even across chunk boundaries.
// This keeps the source matter editable without rendering every cube face.
template<class SampleTree,class Ground=NoGround>
void mesh(Geometry& shell,Geometry& sprigs,Bounds bounds,SampleTree sample,bool detail,
          Geometry* rich=nullptr,const Ground& ground={}){
    const Cell lo=bounds.lo-Cell{1,1,1};
    const Cell dim=bounds.hi-bounds.lo+Cell{2,2,2};
    const auto index=[&](Cell p){p=p-lo;return (std::size_t(p.z)*dim.y+p.y)*dim.x+p.x;};
    const auto count=std::size_t(dim.x)*dim.y*dim.z;
    std::vector<unsigned char> matter(count);
    for(int z=lo.z;z<lo.z+dim.z;++z)for(int y=lo.y;y<lo.y+dim.y;++y)
        for(int x=lo.x;x<lo.x+dim.x;++x){const Cell p{x,y,z};matter[index(p)]=sample(p);}
    const auto id=[&](Cell p){return matter[index(p)];};
    struct Dual {Vec p,n;bool ready=false;};
    std::vector<Dual> dual(count);
    const auto vertex=[&](Cell c)->Dual{
        auto& v=dual[index(c)];if(v.ready)return v;
        Vec sum{},normal{};int crossings=0;
        for(int axis=0;axis<3;++axis){
            const int u=(axis+1)%3,w=(axis+2)%3;
            for(int a=0;a<2;++a)for(int b=0;b<2;++b){
                Cell from=c;from[u]+=a;from[w]+=b;Cell to=from;to[axis]++;
                const bool solid=id(from)!=Air,other=id(to)!=Air;
                if(solid==other)continue;
                Vec p=(from-bounds.lo).v()+Vec{.5,.5,.5};p[axis]+=.5;
                sum+=p;normal[axis]+=solid?1.0:-1.0;++crossings;
            }
        }
        if(crossings){v.p=sum/double(crossings);v.n=unit(normal);}
        v.ready=true;return v;
    };
    const auto triangle=[&](Dual a,Dual b,Dual c,int material,Vec face){
        const Vec geometric=unit(cross(b.p-a.p,c.p-a.p));
        if(length(geometric)<1e-8)return;
        if(dot(geometric,face)<0)std::swap(b,c);
        for(const auto& v:{a,b,c}){
            const Vec n=unit(v.n+face*.24);
            const Vec p=v.p;
            shell.points.push_back({float(p.x),float(p.y),float(p.z),float(n.x),float(n.y),float(n.z),
                float(p.x+p.z),float(p.y),float(material),1,1,1});
        }
    };
    for(int z=bounds.lo.z;z<bounds.hi.z;++z)for(int y=bounds.lo.y;y<bounds.hi.y;++y)
        for(int x=bounds.lo.x;x<bounds.hi.x;++x){
            const Cell p{x,y,z};const int material=id(p);if(!material)continue;
            for(int side=0;side<6;++side){
                if(id(p+Sides[side]))continue;
                const int axis=side/2,u=(axis+1)%3,w=(axis+2)%3;
                Cell c=p;if(!(side%2))c[axis]--;c[u]--;c[w]--;
                Cell d=c,e=c,f=c;d[u]++;e[u]++;e[w]++;f[w]++;
                const auto a=vertex(c),b=vertex(d),q=vertex(e),r=vertex(f);
                const Vec n=Sides[side].v();
                triangle(a,b,q,material,n);triangle(a,q,r,material,n);
                // Small folded, double-sided leaves on a subset of exposed
                // crown faces. Actual silhouette detail, not a green texture.
                if(!detail)continue;
                if(material!=Leaves && (!rich || material!=Timber || axis==1))continue;
                const auto key=CellHash{}(p+Sides[side]*97);
                if(material==Timber){
                    rootAccent(*rich,p,bounds.lo,n,(a.p+b.p+q.p+r.p)/4.,std::uint32_t(key),ground);
                    continue;
                }
                if(!rich&&key%2!=0)continue;
                const Vec center=(a.p+b.p+q.p+r.p)/4.0;
                Vec tangent{};tangent[u]=1;Vec bitangent{};bitangent[w]=1;
                if(rich)crownAccent(*rich,center,n,tangent,bitangent,p,side,std::uint32_t(key));
                if(key%2!=0)continue;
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
