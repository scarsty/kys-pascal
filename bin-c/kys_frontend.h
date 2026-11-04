#pragma once

struct GameRuntime;
struct BattleCommandResolvedEvent;

#include <string>
#include <vector>
#include "kys_game.h"

// Null selects the existing SDL frontend. The headless frontend owns input and
// presentation only; scripts, inventory, gates and combat calculations are shared.
struct GameFrontend
{
    virtual ~GameFrontend() = default;
    virtual void text(const std::string& value, int head = -1) = 0;

    virtual void context(const std::string&) { }

    virtual int choose(const std::string& title, const std::vector<std::string>& options, bool cancel = true) = 0;
    virtual int number(int minimum, int maximum, int initial) = 0;
    virtual BattleCommand battleCommand(GameRuntime& game, int actor) = 0;
    virtual void battleEffect(const BattleCommandResolvedEvent&) { }
    virtual void commandResult(const ActionResult&) { }
    virtual int roster(const std::vector<int>& roles, const std::vector<std::string>& names) = 0;
    virtual bool inputText(std::string& value) = 0;
    virtual bool aim(int actor, int step, int area, int range, int& x, int& y) = 0;
    virtual void instruction(int script, int pc, int opcode) = 0;
};



bool HasLegacyFrontend(const GameRuntime& game);

// Size is a presentation property. A headless session never creates an SDL surface.
int ScreenWidth();
int ScreenHeight();

// Temporary adapter event playback while the remaining controllers cut over.
void PlayLegacyGameEvents(GameRuntime& game);
void DriveLegacyGameStep(GameRuntime& game);

ActionResult UseGuiItem(GameRuntime& game, int item);
ActionResult UseGuiPartySkill(GameRuntime& game, PartySkill skill);
std::filesystem::path GuiGameSlotPath(const GameRuntime& game, int slot);
std::filesystem::path GuiGameSlotDisplayPath(const GameRuntime& game, int slot);
ActionResult SaveGuiGameSlot(GameRuntime& game, int slot);
ActionResult LoadGuiGameSlot(GameRuntime& game, int slot);

void CallEvent(GameRuntime& game, int script);
