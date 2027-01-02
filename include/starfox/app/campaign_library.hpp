#pragma once
#include "starfox/campaign/pack.hpp"
#include "starfox/app/campaign_briefings.hpp"
#include "starfox/campaign/interception_pack.hpp"
#include <cctype>
#include <optional>
#include <utility>

namespace starfox::app {
struct CampaignEntry {
    std::string title,error;
    std::filesystem::path file,data_directory;
    std::optional<campaign::Pack> pack;
    bool ex{},checkpoint{};
    unsigned players{1};
    bool interception{};
    std::filesystem::path speech_cache;
    bool sf2{};
    bool allows(unsigned count) const noexcept {
        return count>=1 && count<=2 && (players&(1U<<(count-1U)))!=0;
    }
};
inline std::filesystem::path campaign_data_directory(const std::filesystem::path& root,const campaign::Pack& pack) {
    return root/"campaigns"/("pack-"+pack.id)/("revision-"+std::to_string(pack.revision));
}
struct CampaignCatalog {
    std::vector<CampaignEntry> entries;
    std::string notice;
    std::filesystem::path data_root;
};
inline std::filesystem::path builtin_campaign_data_directory(const std::filesystem::path& root,bool ex,bool shared_mobile_storage) {
    return shared_mobile_storage?root:root/"campaigns"/(ex?"builtin-ex":"builtin-original");
}
inline constexpr bool shared_builtin_campaign_storage=
#if defined(__ANDROID__)
    true;
#else
    false;
#endif
inline const char* campaign_checkpoint_filename(bool strategic,bool builtin,bool ex,bool shared=shared_builtin_campaign_storage) {
    return strategic?"interception-checkpoint.sfe":builtin && shared?
        (ex?"builtin-ex-checkpoint.sfe":"builtin-original-checkpoint.sfe"):"campaign-checkpoint.sfe";
}
inline CampaignCatalog scan_campaigns(const std::filesystem::path& library,const std::filesystem::path& data_root,bool enable_sf2=false,const std::filesystem::path& sf2_rom={}) {
    CampaignCatalog result;
    result.data_root=data_root;
    result.entries.push_back({"Original",{}, {},builtin_campaign_data_directory(data_root,false,shared_builtin_campaign_storage),{},false,false,1});
    result.entries.push_back({"Star Fox EX",{}, {},builtin_campaign_data_directory(data_root,true,shared_builtin_campaign_storage),{},true,false,3});
    std::error_code ec;
    if(std::filesystem::exists(library,ec)) {
        std::vector<std::filesystem::path> paths;
        for(std::filesystem::directory_iterator it(library,ec),end;!ec && it!=end;it.increment(ec)) {
            auto extension=it->path().extension().string();
            std::transform(extension.begin(),extension.end(),extension.begin(),[](unsigned char c){return static_cast<char>(std::tolower(c));});
            if((extension==".sfcp" || extension==".sfei") && it->is_regular_file(ec)) paths.push_back(it->path());
            if(paths.size()>256) {result.notice="More than 256 packs. Split this library into smaller folders.";paths.clear();break;}
        }
        if(ec) result.notice="Cannot read part of the campaign folder: "+ec.message();
        std::sort(paths.begin(),paths.end());
        if(paths.size()>256) paths.resize(256);
        for(const auto& path:paths) {
            CampaignEntry entry;entry.file=path;
            const auto filename=path.filename().u8string();entry.title.assign(filename.begin(),filename.end());
            try {
                auto extension=path.extension().string();
                std::transform(extension.begin(),extension.end(),extension.begin(),[](unsigned char c){return static_cast<char>(std::tolower(c));});
                entry.interception=extension==".sfei";
                entry.pack=entry.interception?campaign::load_interception_pack(path).encounters:campaign::load(path);const auto& pack=*entry.pack;
                entry.title=pack.title;entry.ex=pack.ex;entry.players=pack.player_counts;
                entry.data_directory=entry.interception?data_root/"campaigns"/("interception-"+pack.id)/("revision-"+std::to_string(pack.revision)):campaign_data_directory(data_root,pack);
                if(!entry.interception && !pack.dialogue.empty()) {
                    auto sidecar=path;sidecar.replace_extension(".sfevoice");
                    std::error_code speech_error;
                    if(std::filesystem::is_regular_file(sidecar,speech_error))entry.speech_cache=std::move(sidecar);
                }
                for(auto& existing:result.entries) if(existing.pack && existing.pack->id==pack.id && existing.pack->revision==pack.revision) {
                    existing.error=entry.error="Duplicate campaign ID and revision. Keep one pack to avoid mixed saves.";
                }
            } catch(const std::exception& error) {entry.error=error.what();}
            result.entries.push_back(std::move(entry));
        }
    } else if(ec) result.notice="Cannot read the campaign folder: "+ec.message();
    if(enable_sf2) {
        CampaignEntry entry;entry.title="Star Fox 2 (Vanilla)";entry.sf2=true;
        entry.file=sf2_rom;entry.data_directory=data_root/"campaigns"/"builtin-sf2";
        if(sf2_rom.empty() || !std::filesystem::is_regular_file(sf2_rom,ec))
            entry.error="Configure your local SF2 ROM to play this campaign.";
        result.entries.push_back(std::move(entry));
    }
    for(auto& entry:result.entries) {
        ec.clear();entry.checkpoint=!entry.sf2 && entry.error.empty() && (!entry.pack || entry.pack->route)
            && std::filesystem::is_regular_file(entry.data_directory/campaign_checkpoint_filename(entry.interception,!entry.pack,entry.ex),ec);
    }
    return result;
}
struct CampaignLaunch {
    std::optional<campaign::Pack> pack;
    std::filesystem::path data_directory;
    bool ex{},resume{};
    unsigned players{1}; // Zero means retain the saved mode when resuming.
    std::filesystem::path interception;
    std::filesystem::path speech_cache;
    unsigned speech_volume{100};
    unsigned touch_players{}; // Per-launch ownership mask, not saved gameplay.
    std::filesystem::path sf2;
};
enum class CampaignAction {up,down,left,right,accept,back,import_pack};
class CampaignMenu {
public:
    explicit CampaignMenu(CampaignCatalog catalog):catalog_(std::move(catalog)) {
        if(catalog_.entries.empty()) throw std::runtime_error("Campaign catalog is empty");
    }
    const CampaignCatalog& catalog() const noexcept {return catalog_;}
    const CampaignEntry& entry() const {return catalog_.entries.at(selected_);}
    std::size_t selected() const noexcept {return selected_;}
    unsigned action() const noexcept {return action_;}
    unsigned players() const noexcept {return players_;}
    bool speech_available() const noexcept {return !entry().speech_cache.empty();}
    bool cached_speech() const noexcept {return cached_speech_;}
    unsigned speech_volume() const noexcept {return speech_volume_;}
    unsigned touch_players() const noexcept {return touch_players_;}
    bool briefing_available() const noexcept {return !entry().interception && entry().pack && !entry().pack->mission_briefings.empty();}
    bool briefing() const noexcept {return briefing_;}
    std::size_t briefing_page() const noexcept {return briefing_page_;}
    const std::vector<CampaignBriefingPage>& briefing_pages() const noexcept {return briefing_pages_;}
    unsigned action_count() const noexcept {return entry().sf2?2U:(speech_available()?6U:entry().interception?5U:4U)+(briefing_available()?1U:0U);}
    unsigned action_spacing() const noexcept {return action_count()>6?12U:action_count()>4?14U:16U;}
    bool details() const noexcept {return details_;}
    bool cancelled() const noexcept {return cancelled_;}
    bool take_import_request() noexcept {return std::exchange(import_requested_,false);}
    const std::string& message() const noexcept {return message_;}
    void select(std::size_t row) {if(row<catalog_.entries.size()) {selected_=row;players_=entry().allows(1)?1:2;cached_speech_=false;speech_volume_=100;touch_players_=0;briefing_=false;briefing_page_=0;briefing_pages_.clear();message_.clear();}}
    void select_action(unsigned row) {if(row<action_count()) {action_=row;message_.clear();}}
    std::optional<CampaignLaunch> input(CampaignAction input) {
        message_.clear();
        if(briefing_) {
            if(input==CampaignAction::back || input==CampaignAction::accept)briefing_=false;
            else if((input==CampaignAction::left || input==CampaignAction::up) && briefing_page_)--briefing_page_;
            else if((input==CampaignAction::right || input==CampaignAction::down) && briefing_page_+1<briefing_pages_.size())++briefing_page_;
            return {};
        }
        if(input==CampaignAction::import_pack) {if(!details_)import_requested_=true;return {};}
        if(input==CampaignAction::back) {if(details_) details_=false;else cancelled_=true;return {};}
        if(input==CampaignAction::up || input==CampaignAction::down) {
            const int delta=input==CampaignAction::down?1:-1;
            if(details_) action_=static_cast<unsigned>((int(action_)+delta+int(action_count()))%int(action_count()));
            else select((selected_+catalog_.entries.size()+delta)%catalog_.entries.size());
        } else if(details_ && (input==CampaignAction::left || input==CampaignAction::right || (input==CampaignAction::accept && (action_==2 || (entry().interception && action_==3) || (speech_available() && (action_==3 || action_==4)))))) {
            if(action_==2 && entry().allows(3-players_)) players_=3-players_;
            else if(speech_available() && action_==3)cached_speech_=!cached_speech_;
            else if(speech_available() && action_==4)speech_volume_=static_cast<unsigned>(std::clamp(int(speech_volume_)+(input==CampaignAction::left?-10:10),0,100));
            else if(entry().interception && action_==3)touch_players_=(touch_players_+(input==CampaignAction::left?3:1))%4;
        } else if(input==CampaignAction::accept) {
            if(!details_) {details_=true;action_=0;players_=entry().allows(1)?1:2;}
            else if(action_==action_count()-1) details_=false;
            else if(!entry().error.empty()) message_=entry().error;
            else if(briefing_available() && action_==action_count()-2) {
                briefing_pages_=campaign_briefing_pages(*entry().pack);briefing_page_=0;briefing_=!briefing_pages_.empty();
            }
            else if(action_==1 && !entry().checkpoint) message_="No mission checkpoint has been saved yet.";
            else if(action_<2) return CampaignLaunch{entry().pack,entry().data_directory,entry().ex,action_==1,action_==1?0:players_,entry().interception?entry().file:std::filesystem::path{},cached_speech_?entry().speech_cache:std::filesystem::path{},speech_volume_,touch_players_,entry().sf2?entry().file:std::filesystem::path{}};
        }
        return {};
    }
private:
    CampaignCatalog catalog_;
    std::size_t selected_{};
    unsigned action_{},players_{1};
    bool details_{},cancelled_{},import_requested_{};
    bool cached_speech_{};
    unsigned speech_volume_{100};
    unsigned touch_players_{};
    std::string message_;
    bool briefing_{};std::size_t briefing_page_{};std::vector<CampaignBriefingPage> briefing_pages_;
};
} // namespace starfox::app
