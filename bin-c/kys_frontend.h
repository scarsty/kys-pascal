#pragma once

struct GameRuntime;
struct BattleCommandResolvedEvent;

#include <string>
#include <vector>
#include "kys_game.h"
#include "kys_save_slots.h"

// Window dimensions and local event playback belong to the SDL frontend.
int ScreenWidth();
int ScreenHeight();

void PlayGuiGameEvents(GameRuntime& game);
void DriveGuiGameStep(GameRuntime& game);
bool AnswerGuiScriptInput(GameRuntime& game);

ActionResult UseGuiItem(GameRuntime& game, int item);
ActionResult UseGuiPartySkill(GameRuntime& game, PartySkill skill);
