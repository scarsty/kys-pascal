#pragma once
#include "kys_view.h"
#include "kys_content.h"
#include "kys_random.h"
namespace kysppc
{
// Policy calculations borrow records and receive only their owner's random stream.
// Mutable role arguments are supplied separately by Campaign.
struct RuleExecution : GameView
{
    GameplayRandom& random;
    RuleExecution(GameView view, GameplayRandom& rng) : GameView(view), random(rng) {}
};
}
