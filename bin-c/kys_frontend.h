#pragma once

#include <string>
#include <vector>
#include "kys_game.h"
#include "kys_presentation_events.h"
#include "kys_save_slots.h"

namespace kysppc
{
class GuiRenderer;
struct BattleCommandResolvedEvent;

// Window dimensions and local event playback belong to the SDL frontend.

int visualRandom();

} // namespace kysppc
