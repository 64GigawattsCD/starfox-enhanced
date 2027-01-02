#include "starfox/campaign/pack.hpp"
#include <iostream>
#include "starfox/simulation/arena_room.hpp"
#include "starfox/assets/rom.hpp"

namespace {
void check(bool ok) {if(!ok) throw std::runtime_error("campaign pack assertion failed");}
template<class F> void rejected(F f) {
    bool failed=false;try {f();}catch(const std::runtime_error&) {failed=true;}
    check(failed);
}
void word(std::vector<std::uint8_t>& out,std::uint32_t n) {
    for(unsigned i=0;i<4;++i) out.push_back(static_cast<std::uint8_t>(n>>(8*i)));
}
void text(std::vector<std::uint8_t>& out,std::string_view value) {
    word(out,static_cast<std::uint32_t>(value.size()));out.insert(out.end(),value.begin(),value.end());
}
std::vector<std::uint8_t> encoded(const std::vector<std::uint8_t>& image,std::string_view id="test") {
    std::vector<std::uint8_t> out{'S','F','E','C','P','K','0','1'};
    word(out,123);word(out,starfox::assets::crc32(image));word(out,static_cast<std::uint32_t>(image.size()));
    word(out,1);word(out,1);text(out,id);text(out,"Test");text(out,"LEVEL1_1");
    word(out,1);word(out,2);word(out,1);out.push_back(image[2]);out.push_back(5);
    word(out,starfox::assets::crc32(out));return out;
}
}
int main(int argc,char** argv) try {
    if(argc==2) {
        const auto pack=starfox::campaign::load(argv[1]);
        std::cout<<pack.id<<" patches="<<pack.patches.size()<<" briefings="<<pack.mission_briefings.size()<<'\n';return 0;
    }
    const std::vector<std::uint8_t> source{0x70,1,0xfc,3,4,5,6,0xaa};
    const auto bytes=encoded(source);
    const auto pack=starfox::campaign::decode(bytes);
    auto image=source;
    starfox::campaign::apply(pack,image,123);
    check(image[2]==5);image[2]=source[2];check(image==source);
    rejected([&]{starfox::campaign::apply(pack,image,124);});check(image==source);
    auto forged=pack;forged.patches.push_back({7,{0xbb},{0xcc}});
    rejected([&]{starfox::campaign::apply(forged,image,123);});check(image==source);
    forged=pack;forged.patches.push_back(pack.patches[0]);
    rejected([&]{starfox::campaign::apply(forged,image,123);});check(image==source);
    forged=pack;forged.patches[0].offset=999;
    rejected([&]{starfox::campaign::apply(forged,image,123);});check(image==source);
    for(std::size_t length=0;length<bytes.size();++length)
        rejected([&]{(void)starfox::campaign::decode(std::span(bytes).first(length));});
    auto corrupt=bytes;corrupt[20]^=1;
    rejected([&]{(void)starfox::campaign::decode(corrupt);});
    rejected([&]{(void)starfox::campaign::decode(encoded(source,"../escape"));});
    auto trailing=bytes;trailing.resize(bytes.size()-4);trailing.push_back(0);
    word(trailing,starfox::assets::crc32(trailing));
    rejected([&]{(void)starfox::campaign::decode(trailing);});
    const auto version2=[&](std::vector<starfox::campaign::Dialogue> lines) {
        auto data=bytes;data.resize(data.size()-4);data[7]='2';
        word(data,static_cast<std::uint32_t>(lines.size()));
        for(const auto& line:lines) {word(data,line.offset);text(data,line.id);}
        word(data,starfox::assets::crc32(data));return data;
    };
    const auto v2=version2({{2,"radio-check"}});
    const auto decoded=starfox::campaign::decode(v2);
    check(decoded.dialogue.size()==1 && decoded.dialogue[0].id=="radio-check" && decoded.dialogue[0].offset==2);
    for(std::size_t length=0;length<v2.size();++length)
        rejected([&]{(void)starfox::campaign::decode(std::span(v2).first(length));});
    rejected([&]{(void)starfox::campaign::decode(version2({}));});
    rejected([&]{(void)starfox::campaign::decode(version2({{2,"same"},{3,"same"}}));});
    rejected([&]{(void)starfox::campaign::decode(version2({{2,"one"},{2,"two"}}));});
    rejected([&]{(void)starfox::campaign::decode(version2({{8,"outside"}}));});
    rejected([&]{(void)starfox::campaign::decode(version2({{2,"../bad"}}));});
    starfox::assets::RomImage rom{std::vector<std::uint8_t>(0x8000)};
    rom.mark_authored_dialogue(2,"radio-check");
    check(rom.authored_dialogue_id(0x8002)=="radio-check");
    check(rom.authored_dialogue_id(0x808002)=="radio-check");
    check(rom.authored_dialogue_id(2).empty());
    check(rom.authored_dialogue_id(0x8003).empty());
    check(rom.authored_dialogue_id(0x1008002).empty());
    const auto copied=rom;check(copied.authored_dialogue_id(0x8002)=="radio-check");
    starfox::campaign::Route route{123,0,{{"first","LEVEL1_1",{{"clear",1},{"native-11",starfox::campaign::ending}}},
        {"second","LEVEL1_2",{{"clear",starfox::campaign::ending},{"native-2",0}}}}};
    route.validate();check(route.next(0,1)==1);check(route.next(0,11)==starfox::campaign::ending);
    check(route.next(1,2)==0);check(route.next(1,7)==starfox::campaign::ending);
    auto bad_route=route;bad_route.missions[0].exits={{"clear",starfox::campaign::ending}};
    rejected([&]{bad_route.validate();});
    bad_route=route;bad_route.missions[0].exits={{"clear",1}};bad_route.missions[1].exits={{"clear",0}};
    rejected([&]{bad_route.validate();});
    bad_route=route;bad_route.missions[0].exits[1].name="native-10";rejected([&]{bad_route.validate();});
    const auto version3=[&](const starfox::campaign::Route& r) {
        auto data=bytes;data.resize(data.size()-4);data[7]='3';word(data,0);
        word(data,r.entry);word(data,static_cast<std::uint32_t>(r.missions.size()));
        for(const auto& m:r.missions) {
            text(data,m.id);text(data,m.start_symbol);word(data,static_cast<std::uint32_t>(m.exits.size()));
            for(const auto& e:m.exits) {text(data,e.name);word(data,e.target);}
        }
        word(data,starfox::assets::crc32(data));return data;
    };
    const auto v3=version3(route);const auto routed=starfox::campaign::decode(v3);
    check(routed.route && routed.route->missions.size()==2 && routed.route->entry==0);
    const auto briefing_pack=[&](const std::vector<std::uint8_t>& base,const std::vector<std::string>& lines) {
        std::vector<std::uint8_t> out{'S','F','E','C','P','K','1','4'};word(out,static_cast<unsigned>(base.size()));
        out.insert(out.end(),base.begin(),base.end());word(out,static_cast<unsigned>(lines.size()));
        for(const auto& line:lines)text(out,line);word(out,starfox::assets::crc32(out));return out;
    };
    const auto briefing=briefing_pack(v3,{"CLEAR THE BLOCKADE\nKeep both pilots firing.",""});
    const auto briefed=starfox::campaign::decode(briefing);
    check(briefed.mission_briefings.size()==2 && briefed.mission_briefings[1].empty());
    check(briefed.route->missions.size()==2 && briefed.route->entry==routed.route->entry);
    auto applied=source;starfox::campaign::apply(briefed,applied,123);check(applied[2]==5);
    for(std::size_t n=0;n<briefing.size();++n)rejected([&]{(void)starfox::campaign::decode(std::span(briefing).first(n));});
    for(const auto& lines:std::vector<std::vector<std::string>>{{},{"one"},{"",""},{" \n",""},{std::string(321,'A'),""},{"bad\ttext",""},{std::string(1,char(128)),""}})
        rejected([&]{(void)starfox::campaign::decode(briefing_pack(v3,lines));});
    rejected([&]{(void)starfox::campaign::decode(briefing_pack(bytes,{"No route"}));});
    rejected([&]{(void)starfox::campaign::decode(briefing_pack(briefing,{"Nested",""}));});
    auto corrupt_brief=briefing;corrupt_brief.back()^=1;rejected([&]{(void)starfox::campaign::decode(corrupt_brief);});
    const auto gated_pack=[&](const std::vector<std::uint8_t>& base,unsigned wait=1000,unsigned step=100) {
        std::vector<std::uint8_t> out{'S','F','E','C','P','K','1','5'};word(out,static_cast<std::uint32_t>(base.size()));
        out.insert(out.end(),base.begin(),base.end());word(out,2);
        word(out,1);word(out,0x018003);word(out,wait);word(out,step);word(out,1);
        word(out,100);word(out,0);word(out,0);word(out,10);word(out,10);word(out,0);
        word(out,starfox::assets::crc32(out));return out;
    };
    const auto gate_bytes=gated_pack(briefing);const auto gate_pack=starfox::campaign::decode(gate_bytes);
    check(gate_pack.route->has_flight_gates() && gate_pack.mission_briefings==briefed.mission_briefings);
    check(gate_pack.route->missions[0].flight_gates->origin_cursor==0x018003 && !gate_pack.route->missions[1].flight_gates);
    check(gate_pack.route->identity==starfox::assets::crc32(std::span(gate_bytes).first(gate_bytes.size()-4)));
    for(std::size_t n=0;n<gate_bytes.size();++n)rejected([&]{(void)starfox::campaign::decode(std::span(gate_bytes).first(n));});
    rejected([&]{(void)starfox::campaign::decode(gated_pack(gate_bytes));});
    rejected([&]{(void)starfox::campaign::decode(gated_pack(briefing,100,100));});
    rejected([&]{(void)starfox::campaign::decode(gated_pack(briefing,65537,100));});
    auto corrupt_gate=gate_bytes;corrupt_gate.back()^=1;rejected([&]{(void)starfox::campaign::decode(corrupt_gate);});
    const auto gate_route_pack=[&](unsigned outcome) {
        auto out=gate_bytes;out.resize(out.size()-4);out[7]='6';
        // The first mission owns one gate; append its rule before mission two's presence flag.
        std::vector<std::uint8_t> rule;word(rule,outcome);out.insert(out.end()-4,rule.begin(),rule.end());
        word(out,starfox::assets::crc32(out));return out;
    };
    const auto gate_routed=starfox::campaign::decode(gate_route_pack(11));
    auto objective=gate_routed.route->missions[0].flight_gates->create();
    const auto choose=[&] {return gate_routed.route->next(0,1,objective.gates().complete());};
    check(choose()==1); // Pending is not a success.
    const std::array<starfox::simulation::GatePilot,2> pilots{{{0,0,true,1,0},{0,0,false,2,0}}};
    objective.observe(0x018003,1000,0,pilots);objective.observe(0x018003,900,100,pilots);
    check(choose()==starfox::campaign::ending);
    const auto saved=objective.save_state();objective=gate_routed.route->missions[0].flight_gates->create();
    objective.load_state(saved);check(choose()==starfox::campaign::ending);
    objective=gate_routed.route->missions[0].flight_gates->create();objective.observe(0x018003,1000,0,pilots);
    objective.fail();check(choose()==1);
    check(gate_pack.route->next(0,1,true)==1); // v15 never changes routing.
    check(gate_routed.route->next(0,11,false)==starfox::campaign::ending); // Native outcomes retained.
    for(unsigned invalid:{2U,8U,9U,10U,17U,256U})rejected([&]{(void)starfox::campaign::decode(gate_route_pack(invalid));});
    const auto rule_bytes=gate_route_pack(11);
    for(std::size_t n=0;n<rule_bytes.size();++n)rejected([&]{(void)starfox::campaign::decode(std::span(rule_bytes).first(n));});
    check(routed.route->identity==starfox::assets::crc32(std::span(v3).first(v3.size()-4)));
    for(std::size_t length=0;length<v3.size();++length)
        rejected([&]{(void)starfox::campaign::decode(std::span(v3).first(length));});
    rejected([&]{(void)starfox::campaign::decode(version3(bad_route));});
    bad_route=route;bad_route.entry=1;rejected([&]{(void)starfox::campaign::decode(version3(bad_route));});
    const auto version4=[&](unsigned players,bool ex,bool routes) {
        auto data=routes?v3:bytes;data.resize(data.size()-4);data[7]='4';data[20]=ex?1:0;
        std::vector<std::uint8_t> mask;word(mask,players);
        data.insert(data.begin()+28,mask.begin(),mask.end());
        if(routes) {
            std::vector<std::uint8_t> present;word(present,1);
            data.insert(data.begin()+bytes.size()+4,present.begin(),present.end());
        } else {word(data,0);word(data,0);}
        word(data,starfox::assets::crc32(data));return data;
    };
    check(!pack.declared_players && pack.supports_players(1) && pack.supports_players(2));
    for(unsigned players:{1U,2U,3U}) for(bool routes:{false,true}) {
        const auto data=version4(players,true,routes);const auto p=starfox::campaign::decode(data);
        check(p.declared_players && p.player_counts==players && p.route.has_value()==routes);
        check(p.supports_players(1)==bool(players&1U) && p.supports_players(2)==bool(players&2U));
        check(!p.supports_players(0) && !p.supports_players(3));
        for(std::size_t length=0;length<data.size();++length)
            rejected([&]{(void)starfox::campaign::decode(std::span(data).first(length));});
    }
    check(starfox::campaign::decode(version4(1,false,false)).supports_players(1));
    for(unsigned bad:{0U,4U,0xffffffffU})
        rejected([&]{(void)starfox::campaign::decode(version4(bad,true,false));});
    rejected([&]{(void)starfox::campaign::decode(version4(2,false,false));});
    rejected([&]{(void)starfox::campaign::decode(version4(1,false,true));});
    const auto version5=[&](unsigned features,bool routes=true) {
        auto data=version4(3,true,routes);data.resize(data.size()-4);data[7]='5';
        word(data,features);word(data,starfox::assets::crc32(data));return data;
    };
    const auto v5=version5(1);
    check(starfox::campaign::decode(v5).route->authored_boss_meter);
    check(!starfox::campaign::decode(version4(3,true,true)).route->authored_boss_meter);
    for(unsigned flags:{0U,2U,3U,0xffffffffU})
        rejected([&]{(void)starfox::campaign::decode(version5(flags));});
    rejected([&]{(void)starfox::campaign::decode(version5(1,false));});
    for(std::size_t length=0;length<v5.size();++length)
        rejected([&]{(void)starfox::campaign::decode(std::span(v5).first(length));});
    const auto version6=[&](unsigned features,bool routes=true) {
        auto data=version5(features,routes);data.resize(data.size()-4);data[7]='6';
        word(data,starfox::assets::crc32(data));return data;
    };
    const auto v6=version6(3);const auto component=starfox::campaign::decode(v6);
    check(component.route->authored_boss_meter && component.route->authored_component_meter);
    check(!starfox::campaign::decode(v5).route->authored_component_meter);
    for(unsigned flags:{0U,1U,2U,4U,0xffffffffU})
        rejected([&]{(void)starfox::campaign::decode(version6(flags));});
    rejected([&]{(void)starfox::campaign::decode(version6(3,false));});
    for(std::size_t length=0;length<v6.size();++length)
        rejected([&]{(void)starfox::campaign::decode(std::span(v6).first(length));});
    const auto version7=[&](unsigned kind=1,unsigned players=2,unsigned features=0,std::string_view start="") {
        std::vector<std::uint8_t> data{'S','F','E','C','P','K','0','7'};
        word(data,123);word(data,starfox::assets::crc32(source));word(data,static_cast<std::uint32_t>(source.size()));
        word(data,1);word(data,1);word(data,players);text(data,"arena");text(data,"Arena");text(data,"LEVEL1_1");
        word(data,0);word(data,0);word(data,1);word(data,0);word(data,1);
        text(data,"stage");word(data,kind);text(data,start);word(data,1);text(data,"clear");word(data,starfox::campaign::ending);
        word(data,features);word(data,starfox::assets::crc32(data));return data;
    };
    const auto v7=version7();const auto arena=starfox::campaign::decode(v7);
    check(arena.route->has_arena() && arena.player_counts==2 && !arena.route->authored_boss_meter);
    for(unsigned flags:{0U,1U,3U}) check(starfox::campaign::decode(version7(1,2,flags)).route->has_arena());
    for(unsigned kind:{2U,0xffffffffU}) rejected([&]{(void)starfox::campaign::decode(version7(kind));});
    for(unsigned players:{0U,1U,3U}) rejected([&]{(void)starfox::campaign::decode(version7(1,players));});
    rejected([&]{(void)starfox::campaign::decode(version7(1,2,2));});
    rejected([&]{(void)starfox::campaign::decode(version7(1,2,0,"LEVEL1_1"));});
    rejected([&]{(void)starfox::campaign::decode(version7(0,2,0,"LEVEL1_1"));});
    for(std::size_t length=0;length<v7.size();++length)
        rejected([&]{(void)starfox::campaign::decode(std::span(v7).first(length));});
    const auto version8=[&](unsigned height=128,unsigned count=81,unsigned features=4,unsigned kind=1) {
        std::vector<std::uint8_t> data{'S','F','E','C','P','K','0','8'};
        word(data,123);word(data,starfox::assets::crc32(source));word(data,static_cast<std::uint32_t>(source.size()));
        word(data,1);word(data,1);word(data,2);text(data,"terrain");text(data,"Terrain");text(data,"LEVEL1_1");
        word(data,0);word(data,0);word(data,1);word(data,0);word(data,1);
        text(data,"stage");word(data,kind);word(data,count);
        for(unsigned i=0;i<count;++i)word(data,height);
        text(data,kind==1?"":"LEVEL1_1");word(data,1);text(data,"clear");word(data,starfox::campaign::ending);
        word(data,features);word(data,starfox::assets::crc32(data));return data;
    };
    const auto v8=version8();const auto terrain=starfox::campaign::decode(v8);
    check(terrain.route->has_terrain() && terrain.route->missions[0].terrain[80]==128);
    for(unsigned flags:{4U,5U,7U})check(starfox::campaign::decode(version8(512,81,flags)).route->has_terrain());
    for(unsigned flags:{0U,1U,3U,6U,8U})rejected([&]{(void)starfox::campaign::decode(version8(128,81,flags));});
    for(unsigned count:{0U,80U,82U})rejected([&]{(void)starfox::campaign::decode(version8(128,count));});
    for(unsigned height:{0U,513U,65536U})rejected([&]{(void)starfox::campaign::decode(version8(height));});
    rejected([&]{(void)starfox::campaign::decode(version8(128,81,4,0));});
    for(std::size_t length=0;length<v8.size();++length)
        rejected([&]{(void)starfox::campaign::decode(std::span(v8).first(length));});
    auto bad_terrain=*terrain.route;bad_terrain.missions[0].terrain[0]=513;rejected([&]{bad_terrain.validate();});
    const auto version9=[&](const starfox::simulation::ArenaInterior& room,unsigned features=8,unsigned height=0,unsigned kind=1) {
        std::vector<std::uint8_t> data{'S','F','E','C','P','K','0','9'};
        word(data,123);word(data,starfox::assets::crc32(source));word(data,static_cast<std::uint32_t>(source.size()));
        word(data,1);word(data,1);word(data,2);text(data,"room");text(data,"Room");text(data,"LEVEL1_1");
        word(data,0);word(data,0);word(data,1);word(data,0);word(data,1);
        text(data,"stage");word(data,kind);word(data,height?81:0);
        if(height)for(unsigned i=0;i<81;++i)word(data,height);
        word(data,static_cast<unsigned>(room.solids.size()));
        for(const auto& solid:room.solids) {
            word(data,solid.id);
            for(auto v:solid.minimum)word(data,static_cast<std::uint32_t>(v));
            for(auto v:solid.maximum)word(data,static_cast<std::uint32_t>(v));
        }
        text(data,kind==1?"":"LEVEL1_1");word(data,1);text(data,"clear");word(data,starfox::campaign::ending);
        word(data,features);word(data,starfox::assets::crc32(data));return data;
    };
    const auto room=starfox::simulation::training_interior();const auto v9=version9(room);
    check(starfox::campaign::decode(v9).route->missions[0].interior==room);
    for(unsigned flags:{8U,9U,11U})check(starfox::campaign::decode(version9(room,flags)).route->has_interior());
    for(unsigned flags:{12U,13U,15U})check(starfox::campaign::decode(version9(room,flags,16)).route->has_terrain());
    for(unsigned flags:{0U,1U,3U,4U,7U,10U,12U,14U,16U,0xffffffffU})
        rejected([&]{(void)starfox::campaign::decode(version9(room,flags));});
    rejected([&]{(void)starfox::campaign::decode(version9(room,8,16));});
    rejected([&]{(void)starfox::campaign::decode(version9(room,12,320));});
    rejected([&]{(void)starfox::campaign::decode(version9(room,8,0,0));});
    rejected([&]{(void)starfox::campaign::decode(version9({}));});
    for(unsigned id:{0U,65536U,0xffffffffU}) {
        auto bad=room;bad.solids[0].id=id;rejected([&]{(void)starfox::campaign::decode(version9(bad));});
    }
    auto bad=room;bad.solids[1].id=1;rejected([&]{(void)starfox::campaign::decode(version9(bad));});
    bad=room;std::reverse(bad.solids.begin(),bad.solids.end());rejected([&]{(void)starfox::campaign::decode(version9(bad));});
    bad=room;bad.solids[0].minimum[0]=-8193;rejected([&]{(void)starfox::campaign::decode(version9(bad));});
    bad=room;bad.solids[0].maximum=bad.solids[0].minimum;rejected([&]{(void)starfox::campaign::decode(version9(bad));});
    bad=room;bad.solids.resize(33);rejected([&]{(void)starfox::campaign::decode(version9(bad));});
    for(int x:{-192,-48,48,192}) {
        bad.solids={starfox::simulation::ArenaSolid{1,{x,-256,-1400},{x+1,-255,-1399}}};
        rejected([&]{(void)starfox::campaign::decode(version9(bad));});
    }
    bad.solids={starfox::simulation::ArenaSolid{1,{0,-256,0},{1,-255,1}}};
    rejected([&]{(void)starfox::campaign::decode(version9(bad));});
    for(std::size_t length=0;length<v9.size();++length)
        rejected([&]{(void)starfox::campaign::decode(std::span(v9).first(length));});
    const auto version10=[&](std::vector<std::array<unsigned,8>> phases,unsigned features=16,unsigned kind=1,unsigned extent=0,unsigned period=0,std::vector<starfox::simulation::ArenaBossWeakPoint> parts={},int lock=-1) {
        std::vector<std::uint8_t> data{'S','F','E','C','P','K','1',static_cast<std::uint8_t>(lock>=0?'3':!parts.empty()?'2':extent || period?'1':'0')};
        word(data,123);word(data,starfox::assets::crc32(source));word(data,static_cast<unsigned>(source.size()));
        word(data,1);word(data,1);word(data,2);text(data,"pulse");text(data,"Pulse");text(data,"LEVEL1_1");
        word(data,0);word(data,0);word(data,1);word(data,0);word(data,1);
        text(data,"stage");word(data,kind);word(data,0);word(data,0);
        word(data,static_cast<unsigned>(phases.size()));
        for(const auto& phase:phases)for(auto value:phase)word(data,value);
        if(extent || period || !parts.empty() || lock>=0){word(data,extent);word(data,period);}
        if(!parts.empty() || lock>=0) {
            word(data,static_cast<unsigned>(parts.size()));
            for(const auto& part:parts) {
                word(data,part.id);word(data,part.health);word(data,part.radius);
                for(auto v:part.offset)word(data,static_cast<std::uint32_t>(static_cast<std::int32_t>(v)));
            }
        }
        if(lock>=0)word(data,static_cast<unsigned>(lock));
        text(data,kind==1?"":"LEVEL1_1");word(data,1);text(data,"clear");word(data,starfox::campaign::ending);
        word(data,features);word(data,starfox::assets::crc32(data));return data;
    };
    const std::vector<std::array<unsigned,8>> phases{{1,360,16,20,32,0,1,1},{2,240,12,16,40,128,3,1},{3,120,8,12,48,128,5,1}};
    const auto shield=starfox::simulation::shield_sentry_program();
    const auto v13=version10({},32,1,0,0,{},1);
    const auto locked=starfox::campaign::decode(v13);
    check(locked.route->has_lock_on() && !locked.route->has_boss_program());
    check(starfox::campaign::decode(version10(phases,48,1,0,0,shield.weak_points,1)).route->has_lock_on());
    for(unsigned flags:{0U,16U,34U,36U,40U,48U,64U}) {
        rejected([&]{(void)starfox::campaign::decode(version10({},flags,1,0,0,{},1));});
    }
    rejected([&]{(void)starfox::campaign::decode(version10({},32,0,0,0,{},1));});
    for(int flag:{0,2,255})rejected([&]{(void)starfox::campaign::decode(version10({},32,1,0,0,{},flag));});
    for(std::size_t length=0;length<v13.size();++length)
        rejected([&]{(void)starfox::campaign::decode(std::span(v13).first(length));});
    const auto v12=version10(phases,16,1,0,0,shield.weak_points);
    check(starfox::campaign::decode(v12).route->missions[0].boss_program==shield);
    auto moving_shield=shield;moving_shield.patrol=starfox::simulation::ArenaBossPatrol{96,120};
    check(starfox::campaign::decode(version10(phases,16,1,96,120,shield.weak_points)).route->missions[0].boss_program==moving_shield);
    for(unsigned kind=0;kind<6;++kind) {
        auto invalid=shield.weak_points;
        if(kind==0)invalid.resize(5);
        if(kind==1)invalid[0].id=0;
        if(kind==2)invalid[0].health=1025;
        if(kind==3)invalid[0].radius=97;
        if(kind==4)invalid[0].offset[0]=513;
        if(kind==5)invalid[0].offset={};
        rejected([&]{(void)starfox::campaign::decode(version10(phases,16,1,0,0,invalid));});
    }
    rejected([&]{(void)starfox::campaign::decode(version10({},16,1,0,0,shield.weak_points));});
    for(std::size_t length=0;length<v12.size();++length)
        rejected([&]{(void)starfox::campaign::decode(std::span(v12).first(length));});
    const auto v11=version10(phases,16,1,96,120);
    check(starfox::campaign::decode(v11).route->missions[0].boss_program==starfox::simulation::patrol_sentry_program());
    for(const auto [extent,period]:std::array<std::pair<unsigned,unsigned>,7>{{{0,120},{96,0},{513,120},{96,31},{96,121},{96,1028},{65536,120}}})
        rejected([&]{(void)starfox::campaign::decode(version10(phases,16,1,extent,period));});
    rejected([&]{(void)starfox::campaign::decode(version10({},16,1,96,120));});
    for(std::size_t length=0;length<v11.size();++length)
        rejected([&]{(void)starfox::campaign::decode(std::span(v11).first(length));});
    const auto v10=version10(phases);
    check(starfox::campaign::decode(v10).route->missions[0].boss_program==starfox::simulation::pulse_sentry_program());
    for(unsigned flags:{16U,17U,19U})check(starfox::campaign::decode(version10(phases,flags)).route->has_boss_program());
    for(unsigned flags:{0U,1U,8U,15U,18U,20U,24U,28U,32U,0xffffffffU})
        rejected([&]{(void)starfox::campaign::decode(version10(phases,flags));});
    rejected([&]{(void)starfox::campaign::decode(version10(phases,16,0));});
    rejected([&]{(void)starfox::campaign::decode(version10({}));});
    rejected([&]{(void)starfox::campaign::decode(version10(std::vector<std::array<unsigned,8>>(9,phases[0])));});
    for(unsigned field=0;field<8;++field) {
        auto invalid=phases;invalid[0][field]=0xffffffffU;
        rejected([&]{(void)starfox::campaign::decode(version10(invalid));});
    }
    for(const auto [field,value]:std::array<std::pair<unsigned,unsigned>,11>{{
        {0,0},{0,65536},{1,4097},{2,0},{2,121},{3,121},{4,129},{5,513},{5,1},{6,2},{7,2}}}) {
        auto invalid=phases;invalid[0][field]=value;
        rejected([&]{(void)starfox::campaign::decode(version10(invalid));});
    }
    for(unsigned field:{0U,1U}) {
        auto invalid=phases;invalid[1][field]=invalid[0][field];
        rejected([&]{(void)starfox::campaign::decode(version10(invalid));});
    }
    for(std::size_t length=0;length<v10.size();++length)
        rejected([&]{(void)starfox::campaign::decode(std::span(v10).first(length));});
    const auto mech_pack=[&](std::vector<std::uint8_t> base,std::vector<starfox::simulation::DockSite> sites) {
        std::vector<std::uint8_t> data{'S','F','E','C','P','K','1','7'};
        word(data,static_cast<unsigned>(base.size()));data.insert(data.end(),base.begin(),base.end());word(data,1);word(data,static_cast<unsigned>(sites.size()));
        for(const auto& site:sites) {
            word(data,site.body.id);word(data,site.body.maximum_health);
            for(const auto point:{site.position,site.half_extent,site.socket_offset,site.egress_offset})for(auto v:point)word(data,static_cast<std::uint32_t>(v));
            word(data,site.capture_half_extent);
        }
        word(data,starfox::assets::crc32(data));return data;
    };
    starfox::simulation::DockSite mech{{10,starfox::simulation::DockBodyKind::mech,100}};
    mech.position={-48,-104,-1400};mech.half_extent={32,104,32};mech.socket_offset={0,-152,0};mech.egress_offset={0,-224,0};
    const auto v17=mech_pack(v13,{mech});const auto docked=starfox::campaign::decode(v17);
    check(docked.route->missions[0].mechs==std::vector{mech} && docked.route->has_lock_on());
    rejected([&]{(void)starfox::campaign::decode(mech_pack(v17,{mech}));});
    rejected([&]{(void)starfox::campaign::decode(mech_pack(v13,{}));});
    rejected([&]{(void)starfox::campaign::decode(mech_pack(v13,{mech,mech}));});
    for(unsigned kind=0;kind<5;++kind) {
        auto bad=mech;
        if(kind==0)bad.position[1]=0;
        if(kind==1)bad.body.id=0;
        if(kind==2)bad.egress_offset[1]=-160;
        if(kind==3)bad.half_extent[2]=31;
        if(kind==4)bad.position={0,-104,0};
        rejected([&]{(void)starfox::campaign::decode(mech_pack(v13,{bad}));});
    }
    for(std::size_t length=0;length<v17.size();++length)rejected([&]{(void)starfox::campaign::decode(std::span(v17).first(length));});

    const auto ground_pack=[&](starfox::simulation::DockSite tank,std::array<starfox::simulation::DockPoint,2> entry,bool present=true) {
        std::vector<std::uint8_t> data{'S','F','E','C','P','K','1','8'};
        word(data,v13.size());data.insert(data.end(),v13.begin(),v13.end());word(data,1);word(data,2);
        for(const auto& site:std::vector{mech,tank}) {
            word(data,site.body.id);word(data,site.body.kind==starfox::simulation::DockBodyKind::tank?1:0);word(data,site.body.maximum_health);
            for(const auto point:{site.position,site.half_extent,site.socket_offset,site.egress_offset})for(auto v:point)word(data,static_cast<std::uint32_t>(v));
            word(data,site.capture_half_extent);
        }
        word(data,present);if(present)for(const auto& point:entry)for(auto v:point)word(data,static_cast<std::uint32_t>(v));
        word(data,starfox::assets::crc32(data));return data;
    };
    starfox::simulation::DockSite tank{{20,starfox::simulation::DockBodyKind::tank,100}};
    tank.position={48,-32,-1400};tank.half_extent={48,32,48};tank.socket_offset={0,-40,0};tank.egress_offset={0,-128,0};tank.capture_half_extent=48;
    std::array<starfox::simulation::DockPoint,2> entry{{{-48*256,-256*256,-1400*256},{48*256,-112*256,-1400*256}}};
    const auto v18=ground_pack(tank,entry);const auto mixed=starfox::campaign::decode(v18);
    check(mixed.route->missions[0].mechs==std::vector{mech,tank} && mixed.route->missions[0].ground_spawn()==entry);
    rejected([&]{(void)starfox::campaign::decode(ground_pack(tank,entry,false));});
    for(unsigned n=0;n<5;++n){auto bad=entry;
        if(n==0)bad[1]=bad[0];if(n==1)bad[1]={0,-256*256,0};if(n==2)bad[1][1]=0;
        if(n==3)bad[1][0]=4073*256;if(n==4)bad[1][0]+=1;
        rejected([&]{(void)starfox::campaign::decode(ground_pack(tank,bad));});
    }
    for(std::size_t length=0;length<v18.size();++length)rejected([&]{(void)starfox::campaign::decode(std::span(v18).first(length));});
    std::cout<<"Campaign pack checks passed\n";return 0;
}catch(const std::exception& e) {std::cerr<<e.what()<<'\n';return 1;}
