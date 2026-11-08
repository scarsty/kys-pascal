#pragma once
namespace kysppc
{
struct CampaignData;
struct GameContent;
// Read-only policy inputs exclude control, scripts, exploration and battle state.
struct RuleView
{
    const CampaignData& campaign;
    const GameContent& content;
};
}
