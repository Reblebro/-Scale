#include "../src/dx-geometry-bridge.hpp"
#include "../src/shore-waterline.hpp"
#include <cassert>
#include <cmath>
#include <iostream>
#include <limits>
int main(){
 Geometry g;
 g.points={
   ::Vertex{-.5f,-.5f,.2f,0.f,0.f,1.f,.1f,.2f,3.f,.2f,.3f,.4f},
   ::Vertex{ .5f,-.5f,.2f,0.f,0.f,1.f,.2f,.3f,3.f,.1f,.9f,.4f},
   ::Vertex{0.f,.5f,.2f,0.f,0.f,1.f,.3f,.4f,3.f,.4f,.1f,.8f}
 };
 auto good=dxbridge::pack(g);
 assert(good.triangles.size()==3 && good.discarded==0);
 assert(good.triangles[0].position[0]==-.5f && good.triangles[2].color[2]==.8f);
 assert(good.triangles[1].normal[2]==1.f && good.triangles[1].uv[0]==.2f);
 assert(good.triangles[1].material==3.f);
 assert(sizeof(dxbridge::Vertex)==sizeof(::Vertex));
 // The coastal receiver uses fractional metadata in the shared vertex.
 // DX preview's uint(abs(material)) % 16 must keep its original atlas ID;
 // do not claim that the DX shader draws the OpenGL wetness/caustic effect.
 Geometry tagged=g;
 for(auto& v:tagged.points)v.id+=shore_waterline::OpticsTag;
 const auto coastal=dxbridge::pack(tagged);
 assert(coastal.triangles.size()==good.triangles.size()&&coastal.discarded==0);
 for(std::size_t i=0;i<coastal.triangles.size();++i){
    const auto actual=coastal.triangles[i].material,base=good.triangles[i].material;
    assert(actual==base+shore_waterline::OpticsTag);
    assert(unsigned(std::abs(actual))%16==unsigned(std::abs(base))%16);
 }

 g.points.push_back(g.points[0]); // reject incomplete triangles
 auto partial=dxbridge::pack(g);
 assert(partial.triangles.size()==3 && partial.discarded==1);
 g.points.push_back(g.points[1]);g.points.push_back(g.points[2]);
 g.points[4].x=std::numeric_limits<float>::quiet_NaN();
 auto bad=dxbridge::pack(g);
 assert(bad.triangles.size()==3 && bad.discarded==3);
 std::cout<<"PASS !Scale Geometry -> native DX11/DX12 packed vertex bridge\n";
}
