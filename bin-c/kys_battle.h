// kys_battle.h - 战斗系统
// 对应 kys_battle.pas

#pragma once

struct GameRuntime;
#include "kys_type.h"
#include <string>

// 战斗主流程
bool Battle(GameRuntime& game, int battlenum, int getexp);
bool InitialBField(GameRuntime& game);
void InitialBRole(GameRuntime& game, int i, int rnum, int team, int x, int y);
int SelectTeamMembers(GameRuntime& game);
void BattleMainControl(GameRuntime& game);

// 战斗辅助
void CalMoveAbility(GameRuntime& game);
void ReArrangeBRole(GameRuntime& game);
int BattleStatus(GameRuntime& game);
int BattleMenu(GameRuntime& game, int bnum);
bool MoveBattleActor(GameRuntime& game, int bnum);
bool SelectAim(GameRuntime& game, int bnum, int step, int AreaType = 0, int AreaRange = 0);
bool SelectDirector(GameRuntime& game, int bnum, int step);
void CalCanSelect(GameRuntime& game, int bnum, int mode, int step);

// 攻击系统
void AttackAction(GameRuntime& game, int bnum, int i, int mnum, int level);
void AttackAction(GameRuntime& game, int bnum, int mnum, int level);
void AttackActionAll(GameRuntime& game, int bnum, int mnum, int level);
void ShowMagicName(GameRuntime& game, int mnum, int mode = 0);
int SelectMagic(GameRuntime& game, int rnum);
void SetAnimationPosition(GameRuntime& game, int mode, int step, int range = 0);
void SetAnimationPosition2(GameRuntime& game, int bx1, int by1, int ax1, int ay1, int mode, int step, int range = 0);
void PlayMagicAnimation(GameRuntime& game, int bnum, int enumv, int ForTeam = 0, int mode = 0);

// 伤害计算
void CalHurtRole(GameRuntime& game, int bnum, int mnum, int level);
int CalHurtValue(GameRuntime& game, int bnum1, int bnum2, int mnum, int level);
int CalHurtValue2(GameRuntime& game, int bnum1, int bnum2, int mnum, int level);
void ShowHurtValue(GameRuntime& game, int mode);
void SelectModeColor(GameRuntime& game, int mode, uint32_t& color1, uint32_t& color2, std::string& str, int trans = 0);
void CalPoiHurtLife(GameRuntime& game);
void ClearDeadRolePic(GameRuntime& game);

// 战斗状态管理
void Wait(GameRuntime& game, int bnum);
void RestoreRoleStatus(GameRuntime& game);
void AwardBattleExperience(GameRuntime& game, int actor);
bool AdvanceBattleLevel(GameRuntime& game, int actor);
void AdvanceBattleBook(GameRuntime& game, int actor);
int CalRNum(GameRuntime& game, int team);

// 战斗物品/武功使用
void UsePoison(GameRuntime& game, int bnum, bool targeted = false);
void PlayActionAnimation(GameRuntime& game, int bnum, int mode, int mnum = -1);
void Medicine(GameRuntime& game, int bnum, bool targeted = false);
void MedPoison(GameRuntime& game, int bnum, bool targeted = false);
void UseHiddenWeapon(GameRuntime& game, int bnum, int inum, bool targeted = false);
void Rest(GameRuntime& game, int bnum);
bool TeamModeMenu(GameRuntime& game, int bnum);

// AI 系统
void AutoBattle(GameRuntime& game, int bnum);
void AutoUseItem(GameRuntime& game, int bnum, int list);
void TryMoveAttack(GameRuntime& game, int& Mx1, int& My1, int& Ax1, int& Ay1, int& tempmaxhurt, int bnum, int mnum, int level);
void calline(GameRuntime& game, int& Mx1, int& My1, int& Ax1, int& Ay1, int& tempmaxhurt, int curX, int curY, int bnum, int mnum, int level);
void CalArea(GameRuntime& game, int& Mx1, int& My1, int& Ax1, int& Ay1, int& tempmaxhurt, int curX, int curY, int bnum, int mnum, int level);
void CalPoint(GameRuntime& game, int& Mx1, int& My1, int& Ax1, int& Ay1, int& tempmaxhurt, int curX, int curY, int bnum, int mnum, int level);
void calcross(GameRuntime& game, int& Mx1, int& My1, int& Ax1, int& Ay1, int& tempmaxhurt, int curX, int curY, int bnum, int mnum, int level);
void NearestMove(GameRuntime& game, int& Mx1, int& My1, int bnum);
void NearestMoveByPro(GameRuntime& game, int& Mx1, int& My1, int& Ax1, int& Ay1, int bnum, int TeamMate, int KeepDis, int Prolist, int MaxMinPro, int mode);
