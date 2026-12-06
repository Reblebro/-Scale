#include "../src/dlss-motion-history.hpp"
#include <cassert>
int main(){
    dlssmotion::History h;
    h.begin();assert(!h.observe(1,{{0,0,0}}));h.finish();
    h.begin();auto p=h.observe(1,{{.2,0,0}});assert(p&&p->origin.x==0);assert(!h.finish());
    h.begin();assert(!h.observe(2,{{0,0,0}}));h.finish();
    h.begin();assert(h.observe(2,{{.1,0,0}}));assert(!h.observe(2,{{3,0,0}}));assert(h.finish());
    h.clear();h.begin();assert(!h.observe(2,{{0,0,0}}));
}
