#pragma once
#include <string>

namespace kysppc
{
struct GuiContext;
class GuiResources;
struct TRole;
struct ActionResult;
using GuiMenuCallback = void (*)(GuiContext&, int);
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

} // namespace kysppc
