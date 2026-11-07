// kys_battle.h - 战斗系统
// 对应 kys_battle.pas

#pragma once

#include "kys_records.h"
#include "kys_types.h"
#include <string>

namespace kysppc
{
struct GameState;
struct GameLiveState;
struct GameStateView;
struct GameRuntime;

// 战斗主流程
bool initialBField(GameRuntime& game);
void initialBRole(GameRuntime& game, BattleActorIndex actor, RoleId role, int team, BattlePosition position);

// 战斗辅助
void calMoveAbility(GameRuntime& game);
void reArrangeBRole(GameRuntime& game);
int battleStatus(GameLiveState& state);
bool moveBattleActor(GameRuntime& game, int bnum);
void calCanSelect(GameLiveState& state, int bnum, BattleSelectionMode mode, int step);

// 攻击系统
void beginBattleAttack(GameLiveState& state, int bnum, int i, int mnum, int level);
void attackAction(GameRuntime& game, int bnum, int mnum, int level);
void emitBattleCaption(GameRuntime& game, int mnum, int mode = 0);
void setAnimationPosition(GameRuntime& game, int mode, int step, int range = 0);
void setAnimationPosition2(GameLiveState& state, int bx1, int by1, int ax1, int ay1, int mode, int step, int range = 0);
void emitBattleEffect(GameRuntime& game, int bnum, int enumv, int forTeam = 0);

// 伤害计算
void calHurtRole(GameRuntime& game, int bnum, int mnum, int level);
int calHurtValue(GameRuntime& game, int bnum1, int bnum2, int mnum, int level);
int calHurtValue2(GameRuntime& game, int bnum1, int bnum2, int mnum, int level);
void emitBattleNumbers(GameRuntime& game, int mode);
void calPoiHurtLife(GameRuntime& game);
void clearDeadRolePic(GameRuntime& game);

// 战斗状态管理
void wait(GameLiveState& state, int bnum);
void restoreRoleStatus(GameRuntime& game);
void awardBattleExperience(GameRuntime& game, int actor);
bool advanceBattleLevel(GameRuntime& game, int actor);
void advanceBattleBook(GameRuntime& game, int actor);
int calRNum(const GameStateView& state, int team);

// 战斗物品/武功使用
void usePoison(GameRuntime& game, int bnum, bool targeted = false);
void prepareBattleActionAnimation(GameRuntime& game, int bnum, int mode, int mnum = -1);
void medicine(GameRuntime& game, int bnum, bool targeted = false);
void medPoison(GameRuntime& game, int bnum, bool targeted = false);
void useHiddenWeapon(GameRuntime& game, int bnum, int inum, bool targeted = false);
void rest(GameRuntime& game, int bnum);

// AI 系统
void autoBattle(GameRuntime& game, int bnum);
void autoUseItem(GameRuntime& game, int bnum, int16_t TItem::*field);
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
AttackSearchResult tryMoveAttack(GameRuntime& game, const AttackSearch& search);
MovementSearchResult nearestMoveByPro(GameRuntime& game, const MovementSearch& search);


} // namespace kysppc
