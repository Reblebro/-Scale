#include "../src/peer-lab.hpp"
#include <cassert>
#include <limits>
using namespace scalepeer;
int main(){
 auto ok=parse("SCALE1 42 -12 3899 3\n");
 assert(ok&&encode(*ok)=="SCALE1 42 -12 3899 3\n");
 assert(parse("SCALE1 18446744073709551615 -100000 100000 0\n"));
 for(auto bad : {"SCALE1 0 1 1 0\n","SCALE1 18446744073709551616 0 0 0\n",
  "SCALE1 1 100001 0 1\n","SCALE1 1 0 -100001 1\n","SCALE1 1 0 0 4\n",
  "SCALE1 1 0 0 0","SCALE1  1 0 0 0\n","SCALE1 01 0 0 0\n",
  "SCALE1 1 0 0 0\nextra","SCALE1 1 +0 0 0\n","SCALE1 1 0 0 -1\n",
  "SCALE1 1 -0 0 3\n","SCALE1 1 0 0 0\r\n","SCALE2 1 0 0 0\n"})
  assert(!parse(bad));
 Arena self;
 for(int i=0;i<400;++i){
  int h=(self.local.x<-PadX-100)-(self.local.x>-PadX+100);
  int v=(self.local.z<PadZ-100)-(self.local.z>PadZ+100);
  self.advance(.01,h,v,true,{});
 }
 assert(pad(self.local)==-1&&!self.complete());
 for(int i=0;i<150;++i)self.advance(.01,0,0,true,State{1,-PadX,PadZ,1});
 assert(!self.complete());
 for(int i=0;i<100;++i)self.advance(.01,0,0,true,State{2,PadX,PadZ,1});
 assert(!self.complete()&&self.charge()>.7);
 self.advance(.01,0,0,true,{});
 assert(!self.complete()&&self.charge()==0.);
 for(int i=0;i<130;++i)self.advance(.01,0,0,true,State{3,PadX,PadZ,1});
 assert(self.complete());
}
