// kys_battle.h - 战斗系统
// 对应 kys_battle.pas

#pragma once

#include "kys_records.h"
#include <string>

namespace kysppc
{
struct GameState;
struct GameRuntime;

// 战斗主流程
bool initialBField(GameRuntime& game);
void initialBRole(GameRuntime& game, int i, int rnum, int team, int x, int y);

// 战斗辅助
void calMoveAbility(GameRuntime& game);
void reArrangeBRole(GameRuntime& game);
int battleStatus(GameState& state);
bool moveBattleActor(GameRuntime& game, int bnum);
void calCanSelect(GameState& state, int bnum, int mode, int step);

// 攻击系统
void beginBattleAttack(GameState& state, int bnum, int i, int mnum, int level);
void attackAction(GameRuntime& game, int bnum, int mnum, int level);
void emitBattleCaption(GameRuntime& game, int mnum, int mode = 0);
void setAnimationPosition(GameRuntime& game, int mode, int step, int range = 0);
void setAnimationPosition2(GameState& state, int bx1, int by1, int ax1, int ay1, int mode, int step, int range = 0);
void emitBattleEffect(GameRuntime& game, int bnum, int enumv, int forTeam = 0);

// 伤害计算
void calHurtRole(GameRuntime& game, int bnum, int mnum, int level);
int calHurtValue(GameRuntime& game, int bnum1, int bnum2, int mnum, int level);
int calHurtValue2(GameRuntime& game, int bnum1, int bnum2, int mnum, int level);
void emitBattleNumbers(GameRuntime& game, int mode);
void calPoiHurtLife(GameRuntime& game);
void clearDeadRolePic(GameRuntime& game);

// 战斗状态管理
void wait(GameState& state, int bnum);
void restoreRoleStatus(GameRuntime& game);
void awardBattleExperience(GameRuntime& game, int actor);
bool advanceBattleLevel(GameRuntime& game, int actor);
void advanceBattleBook(GameRuntime& game, int actor);
int calRNum(const GameState& state, int team);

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
void tryMoveAttack(GameRuntime& game, int& mx1, int& my1, int& ax1, int& ay1, int& tempmaxhurt, int bnum, int mnum, int level);
void calline(GameRuntime& game, int& mx1, int& my1, int& ax1, int& ay1, int& tempmaxhurt, int curX, int curY, int bnum, int mnum, int level);
void calArea(GameRuntime& game, int& mx1, int& my1, int& ax1, int& ay1, int& tempmaxhurt, int curX, int curY, int bnum, int mnum, int level);
void calPoint(GameRuntime& game, int& mx1, int& my1, int& ax1, int& ay1, int& tempmaxhurt, int curX, int curY, int bnum, int mnum, int level);
void calcross(GameRuntime& game, int& mx1, int& my1, int& ax1, int& ay1, int& tempmaxhurt, int curX, int curY, int bnum, int mnum, int level);
void nearestMove(GameRuntime& game, int& mx1, int& my1, int bnum);
void nearestMoveByPro(GameRuntime& game, int& mx1, int& my1, int& ax1, int& ay1, int bnum, int teamMate, int keepDis, int prolist, int maxMinPro, int mode);

} // namespace kysppc
