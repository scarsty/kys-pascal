#pragma once

#include "kys_state.h"
#include "kys_game.h"
#include "kys_observation.h"
#include <memory>
#include "kys_save_payload.h"

// Each instance owns its live campaign. Public state access is read-only.
class Game
{
public:
    Game();
    explicit Game(const std::filesystem::path& contentDirectory);
    ~Game();
    Game(const Game&) = delete;
    Game& operator=(const Game&) = delete;
    const GameState& state() const;
    StateObservation observe() const;
    LegalActions legalActions() const;
    ItemUseChoices itemChoices(int item) const;
    PartySkillChoices partySkillChoices(PartySkill skill) const;
    std::optional<BattleRosterDecision> battleRoster() const;
    ActionResult validateAction(const GameAction& action) const;
    ActionResult beginAction(const GameAction& action);
    AdvanceResult advanceAutomatic(WorkBudget budget = {});
    ActionResult submitAndDrain(const GameAction& action);
    ActionResult saveAvailability() const;
    GameSaveCapture captureSave() const;
    ActionResult restoreSave(const GameSavePayload& save);
private:
    std::unique_ptr<GameRuntime> runtime_;
    friend struct GameAccess;
};
