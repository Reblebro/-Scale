#include "../src/thin-material-scatter.hpp"
#include <cassert>
#include <cmath>
#include <iostream>
int main(){
 using thinscatter::response;
 using thinscatter::interior;
 assert(interior(-1.f,1.f,-1.f,.2f)> .8f);
 assert(interior(-1.f,1.f,-1.f,.2f)==interior(1.f,-1.f,-1.f,.2f));
 assert(interior(-1.f,1.f,-1.f,.2f)>interior(-1.f,1.f,-1.f,1.2f));
 assert(interior(1.f,1.f,1.f,.2f)==0.f);
 assert(response(-1.f,1.f,-1.f,.2f)>response(-1.f,1.f,1.f,.2f));
 assert(response(-1.f,1.f,-1.f,.2f)>response(-1.f,1.f,-1.f,1.2f));
 assert(response(-1.f,1.f,-1.f,.2f)>response(-1.f,.05f,-1.f,.2f));
 assert(response(1.f,1.f,1.f,.2f)==0.f);
 assert(response(-.8f,1.f,-.8f,.3f)>.55f);
 assert(response(0.f,1.f,0.f,.2f)>0.f);
 for(int a=-20;a<=20;++a)for(int b=-20;b<=20;++b)for(int c=-20;c<=20;++c){
  auto x=response(a/20.f,b/20.f,c/20.f,.4f);assert(std::isfinite(x)&&x>=0.f&&x<=.75f);
  const float y=interior(a/20.f,b/20.f,c/20.f,.4f);assert(std::isfinite(y)&&y>=0.f&&y<=2.02f);
 }
 std::cout<<"Thin material response: 68921 finite bounded samples, wrap, forward scattering, and optical attenuation passed\n";
}
