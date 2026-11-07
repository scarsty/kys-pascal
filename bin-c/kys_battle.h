#pragma once
#include "kys_state.h"
#include "kys_game.h"
#include "kys_presentation_events.h"
#include <memory>
namespace kysppc
{
struct GameRuntime;
struct BattleExecution;
struct SubmitBattleAction;
struct AnswerBattleRoster;
class Campaign;
class GameplayRandom;
struct GameContent;

class LegacyBattleAccess;
namespace rules { class RemakeCombatRules; class DragonCombat; }
struct AttackSearch { BattleActorIndex actor; int magicId; int level; };
struct AttackSearchResult { BattlePosition move, target; int damage = -1; };
enum class TargetTeam { Enemy, Ally };
enum class PropertyPreference { Lowest = -1, Nearest = 0, Highest = 1 };
enum class TargetCondition { Any, NeedsHealing, NeedsDetox };
struct MovementSearch
{
    BattleActorIndex actor;
    TargetTeam team;
    int distance;
    int property;
    PropertyPreference preference;
    TargetCondition condition;
};
struct MovementSearchResult { BattlePosition move, target; };
struct BattleData
{
    int16_t battleField[8][64][64]{};
    TWarData battleRecord{};
    int currentBattle = 0;
    TBattleRole battleRoles[200] = { };
    int battleRoleCount = 0;
    int battleCursorX = 0;
    int battleCursorY = 0;
    int battleAimX = 0;
    int battleAimY = 0;
    int battleResult = 0;
    int battleRound = 0;
    std::optional<BattleControlContinuation> battleControl;
    std::optional<BattleOperationContinuation> battleOperation;
    std::optional<BattleAttackContinuation> battleAttack;
    uint64_t nextBattleDecision = 1;
};
class BattleSystem
{
public:
    BattleSystem(Campaign& campaign, GameplayRandom& random, std::vector<PresentationEvent>& events);
    BattleExecution execution(GameView view, size_t scriptDepth);
    bool blocksScript(size_t scriptDepth) const;
    ~BattleSystem();
    const BattleData& view() const { return *data_; }
    void resetPresentationCache();
    void setScriptAim(int x, int y);
    void setAnimationPosition(BattleExecution& game, int mode, int step, int range = 0);
    void emitBattleEffect(BattleExecution& game, int bnum, int enumv, int forTeam = 0);
    void emitBattleNumbers(BattleExecution& game, int mode);
    void prepareBattleActionAnimation(BattleExecution& game, int bnum, int mode, int mnum = -1);
    bool advanceBattleControl(BattleExecution& game);
    bool advanceBattleAttack(BattleExecution& game);
    ActionResult submitBattleCommand(BattleExecution& game, const SubmitBattleAction& action);
    ActionResult interruptBattleAuto();
    BattleSceneImage captureBattleScene(const GameView& game);
    void beginBattleOperation(BattleExecution& game, int battle, int getexp, bool returnToScript = false, int winJump = 0, int lossJump = 0);
    bool advanceBattleOperation(BattleExecution& game);
    ActionResult submitBattleRoster(BattleExecution& game, const AnswerBattleRoster& answer);
private:
    Campaign& campaign_;
    GameplayRandom& random_;
    std::vector<PresentationEvent>& events_;
    std::unique_ptr<BattleData> data_;
    std::weak_ptr<const BattleMapImage> presentationMap_;
    void restore(const GameState& snapshot);
    TBattleRole& policyActor(int index) { return data_->battleRoles[index]; }
    bool initialBField(BattleExecution& game);
    void initialBRole(BattleExecution& game, BattleActorIndex actor, RoleId role, int team, BattlePosition position);
    void calMoveAbility(BattleExecution& game);
    void reArrangeBRole(BattleExecution& game);
    int battleStatus();
    bool moveBattleActor(BattleExecution& game, int bnum);
    void calCanSelect(const GameStateView& state, int bnum, BattleSelectionMode mode, int step);
    void beginBattleAttack(size_t scriptDepth, int bnum, int i, int mnum, int level);
    void attackAction(BattleExecution& game, int bnum, int mnum, int level);
    void emitBattleCaption(BattleExecution& game, int mnum, int mode = 0);
    void setAnimationPosition2(const GameStateView& state, int bx1, int by1, int ax1, int ay1, int mode, int step, int range = 0);
    void calHurtRole(BattleExecution& game, int bnum, int mnum, int level);
    int calHurtValue(BattleExecution& game, int bnum1, int bnum2, int mnum, int level);
    int calHurtValue2(BattleExecution& game, int bnum1, int bnum2, int mnum, int level);
    void calPoiHurtLife(BattleExecution& game);
    void clearDeadRolePic(BattleExecution& game);
    void wait(int bnum);
    void restoreRoleStatus(BattleExecution& game);
    void awardBattleExperience(BattleExecution& game, int actor);
    bool advanceBattleLevel(BattleExecution& game, int actor);
    void advanceBattleBook(BattleExecution& game, int actor);
    void usePoison(BattleExecution& game, int bnum, bool targeted = false);
    void medicine(BattleExecution& game, int bnum, bool targeted = false);
    void medPoison(BattleExecution& game, int bnum, bool targeted = false);
    void useHiddenWeapon(BattleExecution& game, int bnum, int inum, bool targeted = false);
    void rest(BattleExecution& game, int bnum);
    void autoBattle(BattleExecution& game, int bnum);
    void autoUseItem(BattleExecution& game, int bnum, int16_t TItem::*field);
    AttackSearchResult tryMoveAttack(BattleExecution& game, const AttackSearch& search);
    MovementSearchResult nearestMoveByPro(BattleExecution& game, const MovementSearch& search);
    void beginBattleControl();
    ActionResult executeBattleCommand(BattleExecution& game, int actor, const BattleCommand& command);
    friend struct GameRuntime;
    friend struct GameFixtureAccess;
    friend class LegacyBattleAccess;
    friend class rules::RemakeCombatRules;
    friend class rules::DragonCombat;
};
int calRNum(const GameStateView& state, int team);
} // namespace kysppc
