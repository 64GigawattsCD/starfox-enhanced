#include "starfox/app/campaign_library.hpp"
#include <chrono>
#include <iostream>
using namespace starfox;
void check(bool value){if(!value) throw std::runtime_error("Campaign library assertion failed");}
void word(std::vector<std::uint8_t>& data,std::uint32_t value){for(unsigned i=0;i<4;++i)data.push_back(static_cast<std::uint8_t>(value>>(8*i)));}
void text(std::vector<std::uint8_t>& data,std::string_view value){word(data,static_cast<std::uint32_t>(value.size()));data.insert(data.end(),value.begin(),value.end());}
void fixture(const std::filesystem::path& path,std::string_view id,unsigned revision,unsigned players=3,bool route=true){
    std::vector<std::uint8_t> data{'S','F','E','C','P','K','0','4'};
    word(data,123);word(data,0);word(data,8);word(data,1);word(data,revision);word(data,players);
    text(data,id);text(data,"Test campaign");text(data,"LEVEL1_1");word(data,0);word(data,0);word(data,route?1:0);
    if(route){word(data,0);word(data,1);text(data,"stage");text(data,"LEVEL1_1");word(data,1);text(data,"clear");word(data,campaign::ending);}
    word(data,assets::crc32(data));std::ofstream stream(path,std::ios::binary);stream.write(reinterpret_cast<const char*>(data.data()),data.size());check(bool(stream));
}
int main() try {
    const auto root=std::filesystem::current_path()/("campaign-library-test-"+std::to_string(std::chrono::steady_clock::now().time_since_epoch().count()));
    check(!std::filesystem::exists(root));std::filesystem::create_directories(root);
    struct Cleanup {std::filesystem::path root;~Cleanup(){std::error_code ec;std::filesystem::remove_all(root,ec);}} cleanup{root};
    auto empty=app::scan_campaigns(root/"missing",root/"data");check(empty.entries.size()==2);
    check(empty.entries[0].data_directory!=empty.entries[1].data_directory);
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
    std::cout<<"Campaign library checks passed\n";return 0;
} catch(const std::exception& error){std::cerr<<error.what()<<'\n';return 1;}
