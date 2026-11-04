#pragma once
#include "kys_native_save.h"

struct GameRuntime;
// kys_main.h - 游戏主流程：启动、行走、菜单、存读档、事件系统
// 对应 kys_main.pas

#include "kys_type.h"
#include "kys_game.h"
#include <functional>
#include <string>
#include <array>

// 程序入口
extern "C" void Run();
void Quit();
void SetMODVersion(GameRuntime& game);
void ReadFiles(GameRuntime& game);

// 游戏流程
void Start(GameRuntime& game);
void ShowIntroduction(GameRuntime& game, const std::string& text);
int WaitAnyKey(GameRuntime& game);

// 行走
void Walk(GameRuntime& game);
bool CanWalk(GameRuntime& game, int x, int y);
bool CheckEntrance(GameRuntime& game);
bool CheckCanEnter(const GameRuntime& game, int snum);
uint32_t UpdateSceneAmi(void* param, SDL_TimerID timerid, uint32_t interval);
int WalkInScene(GameRuntime& game);
void FindWay(GameRuntime& game, int x1, int y1);
void Moveman(GameRuntime& game, int x1, int y1, int x2, int y2);
void ShowSceneName(GameRuntime& game, int snum);
bool SceneTilePassable(const GameRuntime& game, int scene, int x, int y);
bool CanWalkInScene(const GameRuntime& game, int x, int y);
bool CanWalkInScene(const GameRuntime& game, int x1, int y1, int x, int y);
bool CheckEvent1(GameRuntime& game);
void CheckEvent3(GameRuntime& game);

// 菜单
int CommonMenu(GameRuntime& game, int x, int y, int w, int max, const std::string menuString[], int count = 0);
int CommonMenu(GameRuntime& game, int x, int y, int w, int max, int default_, const std::string menuString[], int count = 0);
int CommonMenu(GameRuntime& game, int x, int y, int w, int max, int default_, const std::string menuString[], TPInt1 fn, int count = 0);
int CommonScrollMenu(GameRuntime& game, int x, int y, int w, int max, int maxshow, const std::string menuString[]);
int CommonGridMenu(GameRuntime& game, int x, int y, int cols, int cellW, int maxShowRows, int maxItem, const std::string menuString[], const bool* disabled = nullptr);
int CommonMenu2(GameRuntime& game, int x, int y, int w, const std::string menuString[]);
int SelectOneTeamMember(GameRuntime& game, int x, int y, const std::string& str, int list1, int list2, int list3 = -1);
bool EnterString(GameRuntime& game, std::string& str, int x, int y, int w, int h);

void MenuEsc(GameRuntime& game);
void ShowMenu(GameRuntime& game, int menu);
ActionResult MenuMedcine(GameRuntime& game);
ActionResult MenuMedPoison(GameRuntime& game);
bool MenuItem(GameRuntime& game);
int ReadItemList(GameRuntime& game, int ItemType);
void DrawItemFrame(GameRuntime& game, int x, int y);
ActionResult UseItem(GameRuntime& game, int inum);
bool CanEquip(const GameRuntime& game, int rnum, int inum);
void MenuStatus(GameRuntime& game);
void ShowStatusByTeam(GameRuntime& game, int tnum);
void ShowStatus(GameRuntime& game, int rnum);
void ShowStatus(GameRuntime& game, int rnum, int x, int y);
void ShowStatus(GameRuntime& game, int rnum, const TRole& role, int x, int y);
void ShowSimpleStatus(GameRuntime& game, int rnum, int x, int y);
void ShowSimpleStatus(GameRuntime& game, const TRole& role, int x, int y);
void MenuLeave(GameRuntime& game);
int MenuSystem(GameRuntime& game);
void MenuLoad(GameRuntime& game);
int MenuLoadAtBeginning(GameRuntime& game);
void MenuSave(GameRuntime& game);
void MenuQuit(GameRuntime& game);

// 效果
int EffectMedcine(GameRuntime& game, int role1, int role2);
int EffectMedPoison(GameRuntime& game, int role1, int role2);
int EatOneItem(GameRuntime& game, int rnum, int inum, int times = 1, int display = 1);

// 事件
void CallEvent(GameRuntime& game, int num);

// 云
void CloudCreate(int num);
void CloudCreateOnSide(int num);
bool IsCave(int snum);

int teleport(GameRuntime& game);
int TeleportByList(GameRuntime& game);
