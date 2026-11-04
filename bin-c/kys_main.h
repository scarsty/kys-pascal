#pragma once

struct GameView;

struct GuiContext;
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
void SetMODVersion(GuiContext& game);
void ReadFiles(GuiContext& game);

// 游戏流程
void Start(GuiContext& game);
bool StartNewGame(GuiContext& game);
void ShowIntroduction(GuiContext& game, const std::string& text);
int WaitAnyKey(GuiContext& game);

// 行走
void Walk(GuiContext& game);
int WalkInScene(GuiContext& game);
void FindWay(GuiContext& game, int x1, int y1);
void Moveman(GuiContext& game, int x1, int y1, int x2, int y2);
void ShowSceneName(GuiContext& game, int snum);

// 菜单
int CommonMenu(GuiContext& game, int x, int y, int w, int max, const std::string menuString[], int count = 0);
int CommonMenu(GuiContext& game, int x, int y, int w, int max, int default_, const std::string menuString[], int count = 0);
int CommonMenu(GuiContext& game, int x, int y, int w, int max, int default_, const std::string menuString[], TPInt1 fn, int count = 0);
int CommonScrollMenu(GuiContext& game, int x, int y, int w, int max, int maxshow, const std::string menuString[]);
int CommonGridMenu(GuiContext& game, int x, int y, int cols, int cellW, int maxShowRows, int maxItem, const std::string menuString[], const bool* disabled = nullptr);
int CommonMenu2(GuiContext& game, int x, int y, int w, const std::string menuString[]);
int SelectOneTeamMember(GuiContext& game, int x, int y, const std::string& str, int list1, int list2, int list3 = -1);
bool EnterString(GuiContext& game, std::string& str, int x, int y, int w, int h);

void MenuEsc(GuiContext& game);
void ShowMenu(GuiContext& game, int menu);
int SelectGuiItem(GuiContext& game);
void DrawItemFrame(GuiContext& game, int x, int y);
void MenuStatus(GuiContext& game);
void ShowStatusByTeam(GuiContext& game, int tnum);
void ShowStatus(GuiContext& game, int rnum);
void ShowStatus(GuiContext& game, int rnum, int x, int y);
void ShowStatus(GuiContext& game, int rnum, const TRole& role, int x, int y);
void ShowSimpleStatus(GuiContext& game, int rnum, int x, int y);
void ShowSimpleStatus(GuiContext& game, const TRole& role, int x, int y);
void MenuLeave(GuiContext& game);
int MenuSystem(GuiContext& game);
void MenuLoad(GuiContext& game);
int MenuLoadAtBeginning(GuiContext& game);
void MenuSave(GuiContext& game);
void MenuQuit(GuiContext& game);

// 事件

// 云
void CloudCreate(int num);
void CloudCreateOnSide(int num);
bool IsCave(int snum);

int teleport(GuiContext& game);
int TeleportByList(GuiContext& game);
