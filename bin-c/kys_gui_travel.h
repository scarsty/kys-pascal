#pragma once
#include <string>

namespace kysppc
{
struct GuiContext;
class GuiResources;
struct TRole;
struct ActionResult;
// 云
void cloudCreate(GuiResources& gui, int num);
void cloudCreateOnSide(GuiResources& gui, int num);
bool isCave(int snum);

int teleport(GuiContext& game);
int teleportByList(GuiContext& game);


} // namespace kysppc
