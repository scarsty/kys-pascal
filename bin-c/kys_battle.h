#pragma once
#include "kys_records.h"
#include "kys_continuation.h"
#include "kys_game.h"
#include "kys_script.h"
#include "kys_presentation_events.h"
#include <memory>
namespace kysppc
{
struct BattleStateView;

struct SubmitBattleAction;
struct AnswerBattleRoster;
struct RuleExecution;
class Campaign;
class GameplayRandom;
struct GameContent;

class ScriptBattleAccess;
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
struct BattleScriptReturn { size_t depth; bool victory; int winJump, lossJump; };
struct BattleTransfer
{
    std::optional<int> location, item, actor;
    std::optional<ScriptInvocation> script;
    std::optional<BattleScriptReturn> returned;
};
class BattleSystem
{
public:
    BattleSystem(Campaign& campaign, GameplayRandom& random, std::vector<PresentationEvent>& events);
    BattleTransfer takeTransfer() { return std::exchange(transfer_, {}); }
    bool blocksScript(size_t scriptDepth) const;
    ~BattleSystem();
    const BattleData& view() const { return *data_; }
    void reset();
    void setScriptAim(int x, int y);
    void setAnimationPosition(int mode, int step, int range = 0);
    void emitBattleEffect(int bnum, int enumv, int forTeam = 0);
    void emitBattleNumbers(int mode);
    void prepareBattleActionAnimation(int bnum, int mode, int mnum = -1);
    bool advanceBattleControl();
    bool advanceBattleAttack();
    ActionResult submitBattleCommand(const SubmitBattleAction& action);
    ActionResult interruptBattleAuto();
    BattleSceneImage captureBattleScene();
    void beginBattleOperation(int battle, int getexp, bool returnToScript = false, int winJump = 0, int lossJump = 0);
    bool advanceBattleOperation();
    ActionResult submitBattleRoster(const AnswerBattleRoster& answer);
private:
    std::unique_ptr<BattleView> view_;
    const BattleView& inputs() const { return *view_; }
    RuleExecution policy() const;
    void bind(BattleView view, ScriptMachine& scripts);
    size_t scriptDepth() const;
    ScriptMachine* scripts_ = nullptr;
    BattleTransfer transfer_;
    Campaign& campaign_;
    GameplayRandom& random_;
    std::vector<PresentationEvent>& events_;
    std::unique_ptr<BattleData> data_;
    TBattleRole& policyActor(int index) { return data_->battleRoles[index]; }
    bool initialBField();
    void initialBRole(BattleActorIndex actor, RoleId role, int team, BattlePosition position);
    void calMoveAbility();
    void reArrangeBRole();
    int battleStatus();
    bool moveBattleActor(int bnum);
    void calCanSelect(int bnum, BattleSelectionMode mode, int step);
    void beginBattleAttack(size_t scriptDepth, int bnum, int i, int mnum, int level);
    void attackAction(int bnum, int mnum, int level);
    void emitBattleCaption(int mnum, int mode = 0);
    void setAnimationPosition2(int bx1, int by1, int ax1, int ay1, int mode, int step, int range = 0);
    void calHurtRole(int bnum, int mnum, int level);
    int calHurtValue(int bnum1, int bnum2, int mnum, int level);
    int calHurtValue2(int bnum1, int bnum2, int mnum, int level);
    void calPoiHurtLife();
    void clearDeadRolePic();
    void wait(int bnum);
    void restoreRoleStatus();
    void awardBattleExperience(int actor);
    bool advanceBattleLevel(int actor);
    void advanceBattleBook(int actor);
    void usePoison(int bnum, bool targeted = false);
    void medicine(int bnum, bool targeted = false);
    void medPoison(int bnum, bool targeted = false);
    void useHiddenWeapon(int bnum, int inum, bool targeted = false);
    void rest(int bnum);
    void autoBattle(int bnum);
    void autoUseItem(int bnum, int16_t TItem::*field);
    AttackSearchResult tryMoveAttack(const AttackSearch& search);
    MovementSearchResult nearestMoveByPro(const MovementSearch& search);
    void beginBattleControl();
    ActionResult executeBattleCommand(int actor, const BattleCommand& command);
    friend class Game;
    friend struct GameFixtureAccess;
    friend class ScriptBattleAccess;
    friend class rules::RemakeCombatRules;
    friend class rules::DragonCombat;
};
int calRNum(BattleStateView state, int team);
} // namespace kysppc
