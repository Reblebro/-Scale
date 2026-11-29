#include "../src/dx-geometry-bridge.hpp"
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
 g.points.push_back(g.points[0]); // reject incomplete triangles
 auto partial=dxbridge::pack(g);
 assert(partial.triangles.size()==3 && partial.discarded==1);
 g.points.push_back(g.points[1]);g.points.push_back(g.points[2]);
 g.points[4].x=std::numeric_limits<float>::quiet_NaN();
 auto bad=dxbridge::pack(g);
 assert(bad.triangles.size()==3 && bad.discarded==3);
 std::cout<<"PASS !Scale Geometry -> native DX11/DX12 packed vertex bridge\n";
}
