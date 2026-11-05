#pragma once

#include <string>
#include <vector>
#include "kys_game.h"
#include "kys_presentation_events.h"
#include "kys_save_slots.h"

namespace kysppc
{
class GuiResources;
struct GuiContext;
struct BattleCommandResolvedEvent;

// Window dimensions and local event playback belong to the SDL frontend.
int screenWidth(GuiResources& gui);
int screenHeight(GuiResources& gui);
int visualRandom();

void playGuiGameEvents(GuiContext& game);
void playGuiGameEvents(GuiContext& game, const std::vector<PresentationEvent>& events);
void playScreenFade(GuiContext& game, bool out);
void driveGuiGameStep(GuiContext& game);
bool answerGuiScriptInput(GuiContext& game);

ActionResult useGuiItem(GuiContext& game, int item);
ActionResult useGuiPartySkill(GuiContext& game, PartySkill skill);

} // namespace kysppc
