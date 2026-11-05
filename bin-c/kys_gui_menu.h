#pragma once
#include <span>
#include <string>

namespace kysppc
{
struct GuiContext;
class GuiResources;
struct TRole;
struct ActionResult;
using GuiMenuCallback = void (*)(GuiContext&, int);
// 菜单
int commonMenu(GuiContext& game, int x, int y, int w, std::span<const std::string> menuString, int default_ = 0, GuiMenuCallback fn = nullptr);
int commonScrollMenu(GuiContext& game, int x, int y, int w, int maxshow, std::span<const std::string> menuString);
int commonGridMenu(GuiContext& game, int x, int y, int cols, int cellW, int maxShowRows, std::span<const std::string> menuString, std::span<const bool> disabled = {});
int commonMenu2(GuiContext& game, int x, int y, int w, std::span<const std::string, 2> menuString);
int selectOneTeamMember(GuiContext& game, int x, int y, const std::string& str, int list1, int list2, int list3 = -1);
bool enterString(GuiContext& game, std::string& str, int x, int y, int w, int h);

void menuEsc(GuiContext& game);
void showMenu(GuiContext& game, int menu);
int selectGuiItem(GuiContext& game);
void drawItemFrame(GuiContext& game, int x, int y);

} // namespace kysppc
