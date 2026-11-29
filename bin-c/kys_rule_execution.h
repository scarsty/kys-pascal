#pragma once
#include "kys_view.h"
#include "kys_content.h"
#include "kys_random.h"
namespace kysppc
{
// Policy calculations borrow records and receive only their owner's random stream.
// Mutable role arguments are supplied separately by Campaign.
struct RuleExecution
{
    const CampaignData& campaign;
    const GameContent& content;
    GameplayRandom& random;
    RuleExecution(RuleView view, GameplayRandom& rng) : campaign(view.campaign), content(view.content), random(rng) {}
    operator RuleView() const { return {campaign, content}; }
};
}
