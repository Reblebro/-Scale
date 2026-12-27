// Co-op lobby browser UI geometry and input controls: the default browser
// column never exposes IP:port fields, Advanced-only controls stay hidden in
// keyboard focus until opened, and every control hit-tests at its center.
#include "../src/coop-ui.hpp"
#include <array>
#include <cassert>
#include <cmath>
#include <iostream>
#include <utility>
using namespace scale;
using namespace scale::coopui;
namespace {
bool overlaps(const menuui::Rect& a,const menuui::Rect& b){
    return a.x<b.x+b.w-.01f&&b.x<a.x+a.w-.01f&&a.y<b.y+b.h-.01f&&b.y<a.y+a.h-.01f;
}
}
int main(){
    assert(Count==27);
    for(auto [w,h]:std::array<std::pair<int,int>,8>{{
            {1280,720},{1024,768},{800,600},{1920,1080},{2560,1440},{3440,1440},{640,480},{480,270}}}){
        const auto l=layout(w,h);
        assert(l.s>0&&l.w>0&&l.h>0);
        assert(l.x>=0&&l.y>=0&&l.x+l.w<=w+.05f&&l.y+l.h<=h+.05f);
        assert(hit(0,0,w,h)==-1);
        assert(hit(float(w-1),float(h-1),w,h)==-1);
        for(int i=0;i<Count;++i){
            const auto c=Control(i);
            const auto r=l.box(c);
            assert(r.w>0&&r.h>0);
            assert(r.x>=0&&r.y>=0&&r.x+r.w<=w+.05f&&r.y+r.h<=h+.05f);
            assert(hit(r.x+r.w*.5f,r.y+r.h*.5f,w,h)==i);
            assert(hit(r.x,r.y,w,h)==i);
            assert(hit(r.x+r.w-.01f,r.y+r.h-.01f,w,h)==i);
            if(isAdvanced(c)){
                assert(r.x>=l.x+676.f*l.s);
                assert(r.x+r.w<=w+.05f);
            }else{
                assert(r.x+r.w<=l.x+652.f*l.s+.05f);
            }
            for(int j=i+1;j<Count;++j)assert(!overlaps(r,l.box(Control(j))));
        }
    }
    // Degenerate windows do not claim hit targets.
    assert(!(layout(0,0).s>0)&&hit(1,1,0,0)==-1&&hit(1,1,-10,-10)==-1);
    // Control taxonomy.
    for(int i=0;i<int(Control::Endpoint);++i)assert(!isAdvanced(Control(i)));
    for(int i=int(Control::Endpoint);i<int(Control::Count);++i)assert(isAdvanced(Control(i)));
    for(int i=0;i<MaxVisibleLobbies;++i){
        assert(isLobbyRow(Control(int(Control::Lobby0)+i)));
        assert(lobbyIndex(Control(int(Control::Lobby0)+i))==i);
    }
    assert(!isLobbyRow(Control::Host)&&!isLobbyRow(Control::Search)&&lobbyIndex(Control::Search)==-1);
    // Keyboard navigation skips the Advanced column unless it is open.
    assert(stepVisible(int(Control::Close),1,false)==int(Control::Close));
    assert(stepVisible(int(Control::Search),-1,false)==int(Control::Search));
    assert(stepVisible(int(Control::Close),1,true)==int(Control::Endpoint));
    assert(stepVisible(int(Control::Pitch),1,true)==int(Control::Pitch));
    assert(stepVisible(int(Control::Endpoint),-1,true)==int(Control::Close));
    assert(stepVisible(int(Control::Search),1,true)==int(Control::Lobby0));
    assert(stepVisible(int(Control::Lobby3),1,false)==int(Control::Host));
    assert(stepVisible(int(Control::Host),-1,false)==int(Control::Lobby3));
    for(int i=0;i<Count;++i){
        const int nextUp=stepVisible(i,-1,false),nextDown=stepVisible(i,1,false);
        assert(nextUp<=i&&nextDown>=i);
        assert(isAdvanced(Control(i))||!isAdvanced(Control(nextUp)));
        assert(isAdvanced(Control(i))||!isAdvanced(Control(nextDown)));
    }
    // Slider clamps to [0,1], NaN maps to zero.
    const auto prox=layout(1280,720).box(Control::Proximity);
    assert(slider(prox,prox.x)==0&&slider(prox,prox.x+prox.w*.45f)==0);
    assert(slider(prox,prox.x+prox.w*.9f)==1&&slider(prox,prox.x+prox.w*2)==1);
    assert(slider(prox,std::nanf(""))==0&&slider(prox,-1e30f)==0);
    auto half=slider(prox,prox.x+prox.w*.675f);
    assert(half>.49f&&half<.51f);
    // Text input and join address parsing.
    assert(textInput("Axl's World",40)&&textInput("",1)&&textInput("~!@#$%^&*()",11));
    assert(!textInput("bad\n",40)&&!textInput("bad\t",40)&&!textInput(std::string(41,'a'),40));
    assert(!textInput(std::string("a\0b",3),40));
    auto plain=joinAddress("192.168.1.5:34567");
    assert(plain&&plain->token==0&&plain->address.ip==0xc0a80105u&&plain->address.port==34567);
    auto token=joinAddress("sc1/203.0.113.7:34568/deadbeef");
    assert(token&&token->token==0xdeadbeefu&&token->address.port==34568);
    for(const char* bad:{"","192.168.1.5","192.168.1.5:0","255.255.255.255:10","sc1/1.2.3.4:44/",
            "sc1/1.2.3.4:44/0","not an address","1.2.3.4:70000"})
        assert(!joinAddress(bad));
    // Connection quality bars.
    assert(bars(-1)==0&&bars(0)==0&&bars(NAN)==0&&bars(INFINITY)==0);
    assert(bars(.01)==1&&bars(.25)==1&&bars(.26)==2&&bars(.5)==2&&bars(.51)==3&&bars(.75)==3&&bars(.76)==4);
    std::cout<<"PASS lobby UI controls: responsive browser/advanced layout, hidden advanced focus, slider/text/address/quality controls\n";
}
