#pragma once
#include "kys_campaign.h"

namespace kysppc
{
// Privileged packed-record compatibility, used only by numeric script handlers.
// Each accessor names the affected record family. Growth protections remain at
// the historical write sites; this adapter never normalizes existing records.
class ScriptCampaignAccess
{
    Campaign& campaign_;
public:
    explicit ScriptCampaignAccess(Campaign& campaign) : campaign_(campaign) {}
    TRole& role(int index) const { return campaign_.state_->roles[index]; }
    TItem& item(int index) const { return campaign_.state_->items[index]; }
    TScene& scene(int index) const { return campaign_.state_->scenes[index]; }
    TMagic& magic(int index) const { return campaign_.state_->magics[index]; }
    TShop& shop(int index) const { return campaign_.state_->shops[index]; }
    auto& sceneTiles(int scene) const { return campaign_.state_->sceneTiles[scene]; }
    auto& sceneEvents(int scene) const { return campaign_.state_->sceneEvents[scene]; }
    auto& party() const { return campaign_.state_->teamList; }
    auto& inventory() const { return campaign_.state_->inventory; }
};
} // namespace kysppc
