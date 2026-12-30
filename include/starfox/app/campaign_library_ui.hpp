#pragma once
#include "starfox/app/campaign_library.hpp"
namespace starfox::app {
std::optional<CampaignLaunch> show_campaign_library(CampaignCatalog catalog, const std::filesystem::path& folder, bool reopening=false);
}
