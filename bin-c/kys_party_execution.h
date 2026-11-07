#pragma once
#include "kys_rule_execution.h"
#include "kys_campaign.h"
#include "kys_presentation_events.h"
namespace kysppc
{
struct PartyExecution : RuleExecution
{
    Campaign& campaign;
    std::vector<PresentationEvent>& presentationEvents;
    PartyExecution(GameView view, Campaign& records, GameplayRandom& rng, std::vector<PresentationEvent>& events)
        : RuleExecution(view, rng), campaign(records), presentationEvents(events) {}
};
}
