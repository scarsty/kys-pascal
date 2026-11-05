#pragma once

// kys_main.h - 游戏主流程：启动、行走、菜单、存读档、事件系统
// 对应 kys_main.pas

#include "kys_gui_context.h"
#include "kys_game.h"
#include <functional>
#include <string>
#include <array>

namespace kysppc
{
using GuiMenuCallback = void (*)(GuiContext&, int);
class GuiResources;
struct GameView;
struct GuiContext;

// 程序入口
void run(bool phoneMode = false);
[[noreturn]] void requestQuit();
void setModVersion(GuiContext& game);
void readFiles(GuiContext& game);

// 游戏流程
void start(GuiContext& game);
bool startNewGame(GuiContext& game);
void showIntroduction(GuiContext& game, const std::string& text);
int waitAnyKey(GuiContext& game);

// 行走
void walk(GuiContext& game);
int walkInScene(GuiContext& game);
void findWay(GuiContext& game, int x1, int y1);
void moveman(GuiContext& game, int x1, int y1, int x2, int y2);
void showSceneName(GuiContext& game, int snum);

// 菜单
int commonMenu(GuiContext& game, int x, int y, int w, int max, const std::string menuString[], int count = 0);
int commonMenu(GuiContext& game, int x, int y, int w, int max, int default_, const std::string menuString[], int count = 0);
int commonMenu(GuiContext& game, int x, int y, int w, int max, int default_, const std::string menuString[], GuiMenuCallback fn, int count = 0);
int commonScrollMenu(GuiContext& game, int x, int y, int w, int max, int maxshow, const std::string menuString[]);
int commonGridMenu(GuiContext& game, int x, int y, int cols, int cellW, int maxShowRows, int maxItem, const std::string menuString[], const bool* disabled = nullptr);
int commonMenu2(GuiContext& game, int x, int y, int w, const std::string menuString[]);
int selectOneTeamMember(GuiContext& game, int x, int y, const std::string& str, int list1, int list2, int list3 = -1);
bool enterString(GuiContext& game, std::string& str, int x, int y, int w, int h);

void menuEsc(GuiContext& game);
void showMenu(GuiContext& game, int menu);
int selectGuiItem(GuiContext& game);
void drawItemFrame(GuiContext& game, int x, int y);
void menuStatus(GuiContext& game);
void showStatusByTeam(GuiContext& game, int tnum);
void showStatus(GuiContext& game, int rnum);
void showStatus(GuiContext& game, int rnum, int x, int y);
void showStatus(GuiContext& game, int rnum, const TRole& role, int x, int y);
void showSimpleStatus(GuiContext& game, int rnum, int x, int y);
void showSimpleStatus(GuiContext& game, const TRole& role, int x, int y);
void menuLeave(GuiContext& game);
int menuSystem(GuiContext& game);
void menuLoad(GuiContext& game);
int menuLoadAtBeginning(GuiContext& game);
void menuSave(GuiContext& game);
void menuQuit(GuiContext& game);

// 事件

// 云
void cloudCreate(GuiResources& gui, int num);
void cloudCreateOnSide(GuiResources& gui, int num);
bool isCave(int snum);

int teleport(GuiContext& game);
int teleportByList(GuiContext& game);

} // namespace kysppc
