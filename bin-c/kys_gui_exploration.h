#pragma once
#include <string>

namespace kysppc
{
struct GuiContext;
class GuiResources;
struct TRole;
struct ActionResult;
// 行走
void walk(GuiContext& game);
int walkInScene(GuiContext& game);
void showSceneName(GuiContext& game, int snum);


} // namespace kysppc
