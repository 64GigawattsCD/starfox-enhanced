#pragma once
#include "starfox/campaign/pack.hpp"

namespace starfox::app {
struct CampaignBriefingPage {std::string mission;std::vector<std::string> lines;};
inline std::vector<CampaignBriefingPage> campaign_briefing_pages(const campaign::Pack& pack) {
    std::vector<CampaignBriefingPage> pages;
    if(!pack.route || pack.mission_briefings.size()!=pack.route->missions.size())return pages;
    for(std::size_t mission=0;mission<pack.mission_briefings.size();++mission) {
        const auto& text=pack.mission_briefings[mission];if(text.empty())continue;
        std::vector<std::string> lines;std::size_t at=0;
        while(at<text.size()) {
            const auto newline=text.find('\n',at);const auto end=newline==std::string::npos?text.size():newline;
            if(at==end)lines.emplace_back();
            while(at<end) {
                auto stop=std::min(at+36,end);
                if(stop<end) {const auto space=text.rfind(' ',stop);if(space!=std::string::npos && space>at)stop=space;}
                lines.push_back(text.substr(at,stop-at));at=stop;
                while(at<end && text[at]==' ')++at;
            }
            at=end<text.size()?end+1:end;
        }
        for(std::size_t first=0;first<lines.size();first+=10) {
            CampaignBriefingPage page{pack.route->missions[mission].id,{}};
            page.lines.assign(lines.begin()+first,lines.begin()+std::min(first+10,lines.size()));pages.push_back(std::move(page));
        }
    }
    return pages;
}
}
