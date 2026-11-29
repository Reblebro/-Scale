#include "../src/dx-geometry-bridge.hpp"
#include <cassert>
#include <cmath>
#include <cstring>
#include <iostream>
#include <limits>
#include <stdexcept>

int main(){
    Geometry g;
    const ::Vertex a{0,0,0,0,1,0,0,0,1,1,0,0};
    const ::Vertex b{1,0,0,0,1,0,1,0,1,1,0,0};
    const ::Vertex c{1,0,1,0,1,0,1,1,1,1,0,0};
    const ::Vertex d{0,0,1,0,1,0,0,1,1,1,0,0};
    g.points={a,b,c,a,c,d};
    const auto stream=dxbridge::pack(g);
    const auto mesh=dxbridge::index(stream);
    assert(stream.triangles.size()==6);
    assert(mesh.vertices.size()==4 && mesh.indices.size()==6);
    assert(mesh.indices==std::vector<std::uint32_t>({0,1,2,0,2,3}));
    for(std::size_t i=0;i<mesh.indices.size();++i){
        const auto& rebuilt=mesh.vertices.at(mesh.indices[i]);
        // All 12 vertex components must survive the indexed reconstruction.
        assert(dxbridge::exactBits(rebuilt)==dxbridge::exactBits(stream.triangles[i]));
    }
    const auto repeat=dxbridge::index(stream);
    assert(repeat.indices==mesh.indices);
    ::Vertex uvSeam=a;uvSeam.u=0.75f;
    g.points={a,b,c,uvSeam,c,d};
    assert(dxbridge::packIndexed(g).vertices.size()==5); // preserve UV seam
    ::Vertex normSeam=a;normSeam.nx=1.f;
    g.points={a,b,c,normSeam,c,d};
    assert(dxbridge::packIndexed(g).vertices.size()==5); // preserve hard edge
    ::Vertex matSeam=a;matSeam.id=20.f;
    g.points={a,b,c,matSeam,c,d};
    assert(dxbridge::packIndexed(g).vertices.size()==5); // preserve material edge
    ::Vertex colorSeam=a;colorSeam.r=0.5f;
    g.points={a,b,c,colorSeam,c,d};
    assert(dxbridge::packIndexed(g).vertices.size()==5); // preserve color edge
    // No fake geometry is produced when a source triangle is malformed.
    ::Vertex broken=b; broken.x=std::numeric_limits<float>::quiet_NaN();
    g.points={a,b,c,a,broken,d};
    auto bad=dxbridge::packIndexed(g);
    assert(bad.indices.size()==3 && bad.discarded==3);
    // Partial triangle is discarded, rather than leaking stale indices.
    g.points={a,b,c,a};
    bad=dxbridge::packIndexed(g);
    assert(bad.indices.size()==3 && bad.discarded==1);
    try{
        dxbridge::Result partial;partial.triangles.push_back(mesh.vertices[0]);
        dxbridge::index(partial);
        assert(false && "malformed triangle stream was accepted");
    }catch(const std::invalid_argument&){}
    std::cout<<"PASS DX11/DX12 indexed mesh: preserved complete triangles, UV, normals, materials, color, stable indexing\n";
}
