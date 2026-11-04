#pragma once

struct GuiContext;
struct BattleCommandResolvedEvent;

#include <string>
#include <vector>
#include "kys_game.h"
#include "kys_continuation.h"
#include "kys_save_slots.h"

// Window dimensions and local event playback belong to the SDL frontend.
int ScreenWidth();
int ScreenHeight();
int VisualRandom();

void PlayGuiGameEvents(GuiContext& game);
void PlayGuiGameEvents(GuiContext& game, const std::vector<PresentationEvent>& events);
void PlayScreenFade(GuiContext& game, bool out);
void DriveGuiGameStep(GuiContext& game);
bool AnswerGuiScriptInput(GuiContext& game);

ActionResult UseGuiItem(GuiContext& game, int item);
ActionResult UseGuiPartySkill(GuiContext& game, PartySkill skill);
