#include "starfox/input/arena_touch.hpp"
#include <iostream>
#include "starfox/app/campaign_touch.hpp"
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
    touch.reset();touch.set_tank_aim(2);
    touch.down(1,1,910,820);touch.motion(1,1,950,720);
    check(touch.sample()[1]==(b|aim_right|aim_up));
    touch.down(1,2,550,140);check(touch.held()[1]==(b|aim_right|aim_up|left|up));
    touch.motion(1,1,410,720);check(touch.held()[0]==0 && touch.held()[1]==(left|up));
    touch.set_tank_aim(0);check(touch.sample()[1]==0);
    touch.motion(1,1,910,820);check(touch.sample()[1]==0);
    using starfox::app::CampaignTouch;
    using starfox::app::TouchOverlayLayout;
    const auto layout=TouchOverlayLayout::make(1000,600,{0,0,1000,600});
    CampaignTouch campaign;
    auto point=layout.actions[1];
    campaign.tank_aim(true);
    campaign.update(1,point.x/1000,point.y/600,layout,true);
    campaign.update(1,(point.x-30)/1000,(point.y-30)/600,layout,false);
    check(campaign.buttons()==(b|aim_left|aim_up));
    campaign.update(2,(layout.dpad.x+layout.dpad_unit)/1000,layout.dpad.y/600,layout,true);
    check(campaign.buttons()==(b|aim_left|aim_up|right));
    campaign.release(1);check(campaign.buttons()==right);
    campaign.tank_aim(false);check(campaign.buttons()==0);
    campaign.update(1,point.x/1000,point.y/600,layout,false);check(campaign.buttons()==0);
    campaign.tank_aim(true,true);point=layout.actions[0];
    campaign.update(1,point.x/1000,point.y/600,layout,true);
    campaign.update(1,(point.x-30)/1000,(point.y-30)/600,layout,false);
    check(campaign.buttons()==(a|aim_left|aim_up));
    campaign.update(1,std::numeric_limits<float>::quiet_NaN(),0,layout,false);check(campaign.buttons()==0);
    campaign.tank_aim(false);point=layout.actions[1];
    campaign.update(1,point.x/1000,point.y/600,layout,true);check(campaign.buttons()==b);
    campaign.update(1,0,0,layout,false);check(campaign.buttons()==0);
    // Rotation, safe insets and user scaling all use the current action size.
    for(const auto dimensions:std::array<std::array<float,2>,2>{{{600,1000},{1600,700}}}) {
        starfox::app::TouchLayoutConfig config;config[starfox::app::TouchGroup::actions].scale=1.4F;
        const auto w=dimensions[0],h=dimensions[1];
        const auto resized=TouchOverlayLayout::make(w,h,{30,40,w-20,h-30},config);
        campaign.reset();campaign.tank_aim(true);point=resized.actions[1];
        campaign.update(7,point.x/w,point.y/h,resized,true);
        campaign.update(7,(point.x+resized.action_unit*0.2F)/w,point.y/h,resized,false);
        check(campaign.buttons()==b);
        campaign.update(7,(point.x-resized.action_unit)/w,(point.y-resized.action_unit)/h,resized,false);
        check(campaign.buttons()==(b|aim_left|aim_up));
        campaign.reset();campaign.update(7,point.x/w,point.y/h,resized,false);check(campaign.buttons()==0);
    }
    bool rejected=false;try{ArenaTouch bad{4};}catch(const std::invalid_argument&){rejected=true;}check(rejected);
    std::cout<<"Touch ownership, multitouch, short taps, cancellation, direction and bounds passed\n";
} catch(const std::exception& error){std::cerr<<error.what()<<'\n';return 1;}
