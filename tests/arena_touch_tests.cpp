#include "starfox/input/arena_touch.hpp"
#include <iostream>
#include <limits>
using namespace starfox::input;
void check(bool value){if(!value)throw std::runtime_error("Arena touch assertion failed");}
int main() try {
    ArenaTouch touch{3};
    touch.down(1,1,410,820);touch.down(1,2,410,600); // P1 fire + lock
    touch.down(1,3,775,820); // P2 boost
    check(touch.sample()==std::array<ButtonMask,2>{b|right_shoulder,x});
    touch.up(1,1);check(touch.sample()==std::array<ButtonMask,2>{right_shoulder,x});
    touch.motion(1,2,910,600);check(touch.held()==std::array<ButtonMask,2>{0,x}); // no cross-player handoff
    touch.up(1,3);touch.reset();
    touch.down(1,1,410,820);touch.up(1,1);check(touch.sample()[0]==b && touch.sample()[0]==0); // quick tap
    touch.down(1,1,275,200);touch.cancel(1,1);check(touch.sample()[0]==0);
    touch.down(1,1,50,140);check(touch.sample()[0]==(left|up));
    touch.motion(1,1,175,900);check(touch.sample()[0]==(right|down));
    touch.motion(1,1,std::numeric_limits<int>::max(),900);check(touch.held()[0]==0);
    touch.reset();touch.down(1,1,410,820);touch.down(2,1,910,820);
    touch.cancel(1,1);check(touch.sample()==std::array<ButtonMask,2>{0,b}); // device IDs participate
    touch.reset();check(touch.sample()==std::array<ButtonMask,2>{});
    ArenaTouch hybrid{1};hybrid.down(1,1,910,820);check(hybrid.sample()[1]==0);
    hybrid.down(1,1,410,820);hybrid.down(1,1,275,400);check(hybrid.sample()[0]==b); // duplicate down ignored
    hybrid.down(1,2,410,820);hybrid.up(1,1);check(hybrid.sample()[0]==b); // overlapping fingers own releases
    hybrid.reset();for(int i=0;i<11;++i)hybrid.down(1,i,410,820);
    for(int i=0;i<10;++i)hybrid.up(1,i);check(hybrid.sample()[0]==b && hybrid.sample()[0]==0);
    bool rejected=false;try{ArenaTouch bad{4};}catch(const std::invalid_argument&){rejected=true;}check(rejected);
    std::cout<<"Touch ownership, multitouch, short taps, cancellation, direction and bounds passed\n";
} catch(const std::exception& error){std::cerr<<error.what()<<'\n';return 1;}
