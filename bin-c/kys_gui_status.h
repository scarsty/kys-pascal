#pragma once
#include <string>

namespace kysppc
{
struct GuiContext;
class GuiResources;
struct TRole;
struct ActionResult;
void menuStatus(GuiContext& game);
void showStatusByTeam(GuiContext& game, int tnum);
void showStatus(GuiContext& game, int rnum);
void showStatus(GuiContext& game, int rnum, int x, int y);
void showStatus(GuiContext& game, int rnum, const TRole& role, int x, int y);
void showSimpleStatus(GuiContext& game, int rnum, int x, int y);
void showSimpleStatus(GuiContext& game, const TRole& role, int x, int y);
void menuLeave(GuiContext& game);

} // namespace kysppc
