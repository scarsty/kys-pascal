#pragma once
#include <string>

namespace kysppc
{
struct GuiContext;
class GuiResources;
struct TRole;
struct ActionResult;
// 游戏流程
void start(GuiContext& game);
void driveGuiGameOperation(GuiContext& game);
bool startNewGame(GuiContext& game);
void showIntroduction(GuiContext& game, const std::string& text);
int waitAnyKey(GuiContext& game);


} // namespace kysppc
