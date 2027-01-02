#include "starfox/app/campaign_library.hpp"
#include "starfox/app/mobile_storage.hpp"
#include "starfox/app/campaign_pointer.hpp"
#include "starfox/app/campaign_import.hpp"
#include <chrono>
#include <iostream>
using namespace starfox;
void check(bool value){if(!value) throw std::runtime_error("Campaign library assertion failed");}
void word(std::vector<std::uint8_t>& data,std::uint32_t value){for(unsigned i=0;i<4;++i)data.push_back(static_cast<std::uint8_t>(value>>(8*i)));}
void text(std::vector<std::uint8_t>& data,std::string_view value){word(data,static_cast<std::uint32_t>(value.size()));data.insert(data.end(),value.begin(),value.end());}
void fixture(const std::filesystem::path& path,std::string_view id,unsigned revision,unsigned players=3,bool route=true,bool dialogue=false){
    std::vector<std::uint8_t> data{'S','F','E','C','P','K','0','4'};
    word(data,123);word(data,0);word(data,8);word(data,1);word(data,revision);word(data,players);
    text(data,id);text(data,"Test campaign");text(data,"LEVEL1_1");word(data,0);word(data,dialogue?1:0);
    if(dialogue){word(data,2);text(data,"radio-check");}
    word(data,route?1:0);
    if(route){word(data,0);word(data,1);text(data,"stage");text(data,"LEVEL1_1");word(data,1);text(data,"clear");word(data,campaign::ending);}
    word(data,assets::crc32(data));std::ofstream stream(path,std::ios::binary);stream.write(reinterpret_cast<const char*>(data.data()),data.size());check(bool(stream));
}
void interception_fixture(const std::filesystem::path& path,bool lock_on=false,bool crew=false) {
    std::vector<std::uint8_t> pack{'S','F','E','C','P','K','0','7'};
    word(pack,123);word(pack,0);word(pack,8);word(pack,1);word(pack,1);word(pack,2);
    text(pack,"interception-test");text(pack,"Interception test");text(pack,"LEVEL1_1");
    word(pack,0);word(pack,0);word(pack,1);word(pack,0);word(pack,1);
    text(pack,"arena");word(pack,1);text(pack,"");word(pack,1);text(pack,"clear");word(pack,campaign::ending);word(pack,0);
    word(pack,assets::crc32(pack));
    std::vector<std::uint8_t> bytes{'S','F','E','I','N','T','0','1'};
    if(lock_on || crew){bytes[7]=crew?'4':'3';bytes.push_back(0);bytes.push_back(0);}
    if(crew) {
        bytes.push_back(lock_on);
        for(const std::string_view name:{"FOX","FALCO","PEPPY","SLIPPY"}){bytes.push_back(static_cast<std::uint8_t>(name.size()));bytes.insert(bytes.end(),name.begin(),name.end());}
        bytes.push_back(2);bytes.push_back(1);
    }
    const auto half=[&](unsigned n){bytes.push_back(n&255);bytes.push_back(n>>8);};
    word(bytes,0);word(bytes,0);word(bytes,0);word(bytes,0);half(100);half(8);half(16);bytes.push_back(1);
    half(1);half(1);word(bytes,1000);word(bytes,0);word(bytes,0);half(1);half(10);
    word(bytes,static_cast<unsigned>(pack.size()));bytes.insert(bytes.end(),pack.begin(),pack.end());
    std::ofstream out(path,std::ios::binary);out.write(reinterpret_cast<const char*>(bytes.data()),bytes.size());check(bool(out));
}
int main() try {
    const auto root=std::filesystem::current_path()/("campaign-library-test-"+std::to_string(std::chrono::steady_clock::now().time_since_epoch().count()));
    check(!std::filesystem::exists(root));std::filesystem::create_directories(root);
    struct Cleanup {std::filesystem::path root;~Cleanup(){std::error_code ec;std::filesystem::remove_all(root,ec);}} cleanup{root};
    auto empty=app::scan_campaigns(root/"missing",root/"data");check(empty.entries.size()==2);
    check(empty.entries[0].data_directory!=empty.entries[1].data_directory);
    check(app::builtin_campaign_data_directory(root,false,true)==root && app::builtin_campaign_data_directory(root,true,true)==root);
    check(app::builtin_campaign_data_directory(root,false,false)!=app::builtin_campaign_data_directory(root,true,false));
    check(std::string(app::campaign_checkpoint_filename(false,true,false,true))=="builtin-original-checkpoint.sfe");
    check(std::string(app::campaign_checkpoint_filename(false,true,true,true))=="builtin-ex-checkpoint.sfe");
    check(std::string(app::campaign_checkpoint_filename(false,false,true,true))=="campaign-checkpoint.sfe");
    check(std::string(app::campaign_checkpoint_filename(true,false,true,true))=="interception-checkpoint.sfe");
    const auto sf2_rom=root/"local-sf2.sfc";std::ofstream(sf2_rom)<<"local fixture";
    auto sf2_catalog=app::scan_campaigns(root/"missing",root/"data",true,sf2_rom);
    check(sf2_catalog.entries.size()==3 && sf2_catalog.entries.back().sf2 && !sf2_catalog.entries.back().checkpoint);
    check(sf2_catalog.entries.back().data_directory==root/"data"/"campaigns"/"builtin-sf2");
    app::CampaignMenu sf2_menu{std::move(sf2_catalog)};sf2_menu.select(2);
    check(sf2_menu.action_count()==2);sf2_menu.input(app::CampaignAction::accept);
    const auto sf2_launch=sf2_menu.input(app::CampaignAction::accept);
    check(sf2_launch && sf2_launch->sf2==sf2_rom && sf2_launch->players==1 && !sf2_launch->pack);
    app::CampaignMenu missing_sf2{app::scan_campaigns(root/"missing",root/"data",true)};
    missing_sf2.select(2);missing_sf2.input(app::CampaignAction::accept);
    check(!missing_sf2.input(app::CampaignAction::accept) && !missing_sf2.message().empty());
    check(empty.entries[0].allows(1) && !empty.entries[0].allows(2) && empty.entries[1].allows(2));
    const auto packs=root/std::filesystem::path{u8"campagnes-é"};std::filesystem::create_directories(packs/"nested");
    fixture(packs/"a.sfcp","alpha",1,2);fixture(packs/"b.SFCP","beta",2,1,false);
    std::ofstream(packs/"bad.sfcp")<<"broken";fixture(packs/"nested"/"ignored.sfcp","ignored",1);
    auto catalog=app::scan_campaigns(packs,root/"data");check(catalog.entries.size()==5);
    check(catalog.entries[2].pack->id=="alpha" && catalog.entries[2].allows(2) && !catalog.entries[2].allows(1));
    check(!catalog.entries[4].error.empty());
    const auto checkpoint=catalog.entries[2].data_directory/"campaign-checkpoint.sfe";
    std::filesystem::create_directories(checkpoint.parent_path());std::ofstream(checkpoint)<<"local checkpoint";
    catalog=app::scan_campaigns(packs,root/"data");check(catalog.entries[2].checkpoint);
    app::CampaignMenu menu{catalog};using A=app::CampaignAction;
    check(!menu.input(A::accept));check(menu.details());menu.input(A::down);
    check(!menu.input(A::accept) && !menu.message().empty());menu.input(A::down);menu.input(A::accept);check(menu.players()==1);
    menu.input(A::back);menu.select(2);menu.input(A::accept);check(menu.players()==2);
    auto start=menu.input(A::accept);check(start && start->players==2 && !start->resume && start->pack->id=="alpha");
    menu.select_action(1);auto resume=menu.input(A::accept);check(resume && resume->resume && resume->players==0 && resume->data_directory==checkpoint.parent_path());
    menu.input(A::back);menu.select(4);menu.input(A::accept);check(!menu.input(A::accept) && !menu.message().empty());
    menu.input(A::back);menu.input(A::back);check(menu.cancelled());check(std::filesystem::file_size(checkpoint)==16);
    fixture(packs/"duplicate.sfcp","alpha",1);fixture(packs/"revision.sfcp","alpha",2);
    catalog=app::scan_campaigns(packs,root/"data");unsigned rejected{},other_revision{};
    for(const auto& entry:catalog.entries) if(entry.pack && entry.pack->id=="alpha") {
        if(entry.pack->revision==1) {check(!entry.error.empty() && !entry.checkpoint);++rejected;}
        else {check(entry.error.empty() && !entry.checkpoint);++other_revision;}
    }
    check(rejected==2 && other_revision==1);
    std::ofstream(root/"not-folder")<<"file";check(!app::scan_campaigns(root/"not-folder",root/"data").notice.empty());
    const auto large=root/"large";std::filesystem::create_directories(large);
    for(unsigned i=0;i<257;++i) std::ofstream(large/(std::to_string(i)+".sfcp"))<<"invalid";
    const auto limited=app::scan_campaigns(large,root/"data");check(limited.entries.size()==2 && !limited.notice.empty());
    const auto strategic=root/"strategic";std::filesystem::create_directories(strategic);
    interception_fixture(strategic/"patrol.SFEI");
    auto scenarios=app::scan_campaigns(strategic,root/"data");check(scenarios.entries.size()==3);
    const auto& scenario=scenarios.entries[2];check(scenario.error.empty() && scenario.interception && scenario.players==2 && !scenario.checkpoint);
    check(scenario.data_directory!=app::campaign_data_directory(root/"data",*scenario.pack));
    app::CampaignMenu scenario_menu{scenarios};scenario_menu.select(2);scenario_menu.input(A::accept);
    const auto strategic_launch=scenario_menu.input(A::accept);check(strategic_launch && strategic_launch->interception==strategic/"patrol.SFEI" && strategic_launch->players==2);
    check(strategic_launch->touch_players==0 && scenario_menu.action_count()==5);
    scenario_menu.select_action(3);
    for(unsigned mask=1;mask<=3;++mask){scenario_menu.input(A::accept);check(scenario_menu.touch_players()==mask);}
    scenario_menu.input(A::right);check(scenario_menu.touch_players()==0);
    scenario_menu.input(A::left);check(scenario_menu.touch_players()==3);
    scenario_menu.select_action(0);check(scenario_menu.input(A::accept)->touch_players==3);
    std::filesystem::create_directories(scenario.data_directory);std::ofstream(scenario.data_directory/"campaign-checkpoint.sfe")<<"native";
    check(!app::scan_campaigns(strategic,root/"data").entries[2].checkpoint);
    std::ofstream(scenario.data_directory/"interception-checkpoint.sfe")<<"strategic";
    check(app::scan_campaigns(strategic,root/"data").entries[2].checkpoint);
    app::CampaignMenu resume_touch{app::scan_campaigns(strategic,root/"data")};resume_touch.select(2);resume_touch.input(A::accept);
    resume_touch.select_action(3);resume_touch.input(A::right);resume_touch.input(A::right);resume_touch.select_action(1);
    const auto resumed_touch=resume_touch.input(A::accept);check(resumed_touch && resumed_touch->resume && resumed_touch->players==0 && resumed_touch->touch_players==2);
    resume_touch.select(0);check(resume_touch.touch_players()==0 && resume_touch.action_count()==4);
    std::ofstream(strategic/"broken.sfei")<<"invalid";
    scenarios=app::scan_campaigns(strategic,root/"data");check(scenarios.entries.size()==4 && !scenarios.entries[2].error.empty());
    const auto locked=root/"locked";std::filesystem::create_directories(locked);interception_fixture(locked/"locked.sfei",true);
    check(campaign::load_interception_pack(locked/"locked.sfei").strategy.lock_on);
    check(app::scan_campaigns(locked,root/"data").entries[2].error.empty());
    const auto crew=root/"crew";std::filesystem::create_directories(crew);interception_fixture(crew/"crew.sfei",false,true);
    const auto loaded=campaign::load_interception_pack(crew/"crew.sfei");
    check(!loaded.strategy.lock_on && loaded.strategy.crew->names[2]=="PEPPY" && loaded.strategy.crew->reserves[1]==simulation::ArenaShip::interceptor);
    check(app::scan_campaigns(crew,root/"data").entries[2].error.empty());
    const auto speech=root/"speech";std::filesystem::create_directories(speech);
    fixture(speech/"radio.sfcp","radio",1,3,true,true);
    check(app::scan_campaigns(speech,root/"data").entries[2].speech_cache.empty());
    std::ofstream(speech/"radio.sfevoice")<<"cache validated only on launch";
    auto spoken=app::scan_campaigns(speech,root/"data");check(spoken.entries[2].speech_cache==speech/"radio.sfevoice");
    app::CampaignMenu voices{spoken};voices.select(2);voices.input(A::accept);
    check(voices.speech_available() && voices.action_count()==6 && !voices.cached_speech());
    check(voices.input(A::accept)->speech_cache.empty());
    voices.select_action(3);voices.input(A::right);check(voices.cached_speech());
    voices.select_action(4);for(int i=0;i<12;++i)voices.input(A::left);check(voices.speech_volume()==0);
    for(int i=0;i<15;++i)voices.input(A::right);check(voices.speech_volume()==100);
    voices.input(A::left);voices.select_action(0);auto radio=voices.input(A::accept);
    check(radio && radio->speech_cache==speech/"radio.sfevoice" && radio->speech_volume==90);
    voices.select_action(5);voices.input(A::accept);check(!voices.details());
    voices.select(0);voices.input(A::accept);check(!voices.speech_available() && voices.action_count()==4 && !voices.cached_speech());
    voices.select_action(3);voices.input(A::accept);check(!voices.details());
    const auto mobile=root/"mobile-files";
    std::filesystem::create_directories(mobile);
    const auto first=mobile/"campaigns"/"pack-first"/"revision-1";
    const auto second=mobile/"campaigns"/"pack-second"/"revision-1";
    check(app::mobile_data_directory(mobile,mobile)==std::filesystem::weakly_canonical(mobile));
    check(app::mobile_data_directory(mobile/"",first)==std::filesystem::weakly_canonical(first));
    check(app::mobile_data_directory(mobile,first)!=app::mobile_data_directory(mobile,second));
    check(app::mobile_data_directory(mobile,first/".."/"revision-2")==std::filesystem::weakly_canonical(first.parent_path()/"revision-2"));
    for(const auto& bad:std::array<std::filesystem::path,5>{"relative",{},root,mobile/".."/"escape",root/"mobile-files-other"}) {
        bool rejected=false;try{(void)app::mobile_data_directory(mobile,bad);}catch(const std::invalid_argument&){rejected=true;}
        check(rejected);
    }
    app::CampaignCatalog pages;for(unsigned i=0;i<18;++i)pages.entries.push_back({"Test "+std::to_string(i),{}, {},{}, {},false,false,3});
    app::CampaignMenu tapped{pages};app::CampaignTouch touch;
    const auto tap=[&](float x,float y){touch.down(tapped,1,1,x,y);return touch.up(tapped,1,1,x,y);};
    check(!tap(-1,52) && !tapped.details()); // letterbox/outside
    tap(120,230);check(tapped.selected()==8);tap(120,230);check(tapped.selected()==16);
    tap(120,230);check(tapped.selected()==16);tap(20,230);check(tapped.selected()==8);
    touch.down(tapped,1,1,20,52);touch.down(tapped,1,2,20,100);
    check(!touch.up(tapped,1,2,20,100) && !tapped.details()); // second finger ignored
    check(!touch.up(tapped,1,1,20,52) && tapped.details() && tapped.selected()==8);
    check(!touch.up(tapped,1,1,20,100)); // duplicate release cannot launch
    touch.down(tapped,1,1,20,100);touch.cancel(1,1);check(!touch.up(tapped,1,1,20,100));
    touch.down(tapped,1,1,20,100);check(!touch.up(tapped,1,1,20,120)); // dragged to different action
    tap(230,230);check(!tapped.details());tap(20,52);check(tapped.details());
    auto selected= tap(20,102);check(selected && selected->players==1);
    app::CampaignMenu radio_touch{spoken};radio_touch.select(2);radio_touch.input(A::accept);
    app::campaign_activate(radio_touch,app::campaign_hit(radio_touch,20,158));check(radio_touch.speech_volume()==90);
    app::campaign_activate(radio_touch,app::campaign_hit(radio_touch,240,158));check(radio_touch.speech_volume()==100);
    const auto imported=root/"imports",source=root/"import-source.sfcp";
    const auto read=[](const auto& path){std::ifstream input(path,std::ios::binary);return std::vector<std::uint8_t>{std::istreambuf_iterator<char>(input),{}};};
    fixture(source,"imported",1);const auto original=read(source);
    auto plan=app::plan_campaign_import(original,imported,root/"data");check(!plan.already_installed && !std::filesystem::exists(imported));
    std::filesystem::create_directories(imported);std::filesystem::copy_file(source,plan.destination);
    check(app::plan_campaign_import(original,imported,root/"data").already_installed);
    fixture(source,"imported",1,2);bool conflict=false;
    try{(void)app::plan_campaign_import(read(source),imported,root/"data");}catch(const std::runtime_error&){conflict=true;}
    check(conflict && read(plan.destination)==original);
    fixture(source,"imported",2);check(app::plan_campaign_import(read(source),imported,root/"data").destination!=plan.destination);
    for(const auto& invalid:std::vector<std::vector<std::uint8_t>>{{1,2,3},std::vector<std::uint8_t>(1024*1024+1)}) {
        bool rejected=false;try{(void)app::plan_campaign_import(invalid,imported,root/"data");}catch(const std::runtime_error&){rejected=true;}check(rejected);
    }
    interception_fixture(source);check(app::plan_campaign_import(read(source),imported,root/"data").destination.extension()==".sfei");
    const auto voice_folder=root/"voice-imports";std::filesystem::create_directories(voice_folder);
    fixture(voice_folder/"dialogue.sfcp","voiced",1,3,true,true);
    const auto voice_bytes=[](std::string_view id,unsigned revision,unsigned manifest,std::string_view line) {
        std::vector<std::uint8_t> bytes{'S','F','E','V','O','I','C','E','1'};
        const auto half=[&](unsigned value){bytes.push_back(value&255);bytes.push_back(value>>8);};
        const auto str=[&](std::string_view value){half(static_cast<unsigned>(value.size()));bytes.insert(bytes.end(),value.begin(),value.end());};
        str(id);word(bytes,revision);word(bytes,manifest);word(bytes,0);
        half(1);str("pilot");str("Synthetic test samples");half(1);str(line);str("RADIO CHECK");str("pilot");
        bytes.push_back(1);word(bytes,2);half(100);half(0);word(bytes,assets::crc32(bytes));return bytes;
    };
    const auto voice=voice_bytes("voiced",1,123,"radio-check");
    const auto speech_plan=app::plan_campaign_import(voice,voice_folder,root/"data");
    check(speech_plan.speech && !speech_plan.already_installed && speech_plan.destination==voice_folder/"dialogue.sfevoice");
    const auto reject_voice=[&](const auto& bytes) {bool rejected=false;try{(void)app::plan_campaign_import(bytes,voice_folder,root/"data");}catch(const std::exception&){rejected=true;}check(rejected);};
    reject_voice(voice_bytes("missing",1,123,"radio-check"));
    reject_voice(voice_bytes("voiced",2,123,"radio-check"));
    reject_voice(voice_bytes("voiced",1,999,"radio-check"));
    reject_voice(voice_bytes("voiced",1,123,"unknown"));
    auto corrupt=voice;corrupt.back()^=1;reject_voice(corrupt);
    {std::ofstream file(speech_plan.destination,std::ios::binary);file.write(reinterpret_cast<const char*>(voice.data()),voice.size());}
    const auto stamp=std::filesystem::last_write_time(speech_plan.destination);
    check(app::plan_campaign_import(voice,voice_folder,root/"data").already_installed);
    auto changed=voice;changed.resize(changed.size()-4);changed[changed.size()-2]=1;word(changed,assets::crc32(changed));reject_voice(changed);
    check(read(speech_plan.destination)==voice && std::filesystem::last_write_time(speech_plan.destination)==stamp);
    fixture(voice_folder/"duplicate.sfcp","voiced",1,3,true,true);reject_voice(voice);
    app::campaign_activate(tapped,app::campaign_hit(tapped,230,32));check(!tapped.take_import_request()); // details cannot import
    tapped.input(A::back);app::campaign_activate(tapped,app::campaign_hit(tapped,230,32));check(tapped.take_import_request() && !tapped.take_import_request());
    auto briefing_catalog=app::scan_campaigns(imported,root/"data");
    auto& briefing_pack=*briefing_catalog.entries[2].pack;
    briefing_pack.mission_briefings={"BLOCKADE\nKeep both pilots firing.\n"+std::string(80,'X')};
    auto briefing_pages=app::campaign_briefing_pages(briefing_pack);
    check(briefing_pages.size()==1 && briefing_pages[0].lines.size()==5);
    for(const auto& line:briefing_pages[0].lines)check(line.size()<=36);
    briefing_pack.mission_briefings[0]=std::string(20,'\n')+"FINAL LINE";
    check(app::campaign_briefing_pages(briefing_pack).size()==3);
    app::CampaignMenu briefs{briefing_catalog};briefs.select(2);briefs.input(A::accept);
    check(briefs.action_count()==5);briefs.select_action(3);check(!briefs.input(A::accept) && briefs.briefing());
    check(briefs.briefing_pages().size()==3 && briefs.briefing_page()==0);
    check(!app::campaign_activate(briefs,app::campaign_hit(briefs,120,230)) && briefs.briefing_page()==1);
    briefs.input(A::right);briefs.input(A::right);check(briefs.briefing_page()==2);
    app::CampaignTouch briefing_touch;briefing_touch.down(briefs,1,1,20,230);
    briefs.input(A::left);briefing_touch.up(briefs,1,1,20,230);check(briefs.briefing_page()==1);
    check(app::campaign_hit(briefs,30,115).kind==app::CampaignHitKind::none);
    briefs.input(A::import_pack);check(!briefs.take_import_request());
    briefs.input(A::back);check(!briefs.briefing() && briefs.details() && briefs.action()==3);
    briefs.input(A::accept);check(briefs.briefing_page()==0);briefs.input(A::accept);check(!briefs.briefing());
    briefing_catalog.entries[2].speech_cache="test.sfevoice";
    app::CampaignMenu combined{briefing_catalog};combined.select(2);check(combined.action_count()==7 && combined.action_spacing()==12);
    combined.input(A::accept);combined.select_action(5);combined.input(A::accept);check(combined.briefing());
    std::cout<<"Campaign library, import policy, touch navigation and mobile storage checks passed\n";return 0;
} catch(const std::exception& error){std::cerr<<error.what()<<'\n';return 1;}
