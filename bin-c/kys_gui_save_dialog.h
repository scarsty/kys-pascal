#pragma once
#include <string>

namespace kysppc
{
struct GuiContext;
class GuiResources;
struct TRole;
struct ActionResult;
int menuSystem(GuiContext& game);
void showSaveFailure(GuiContext& game, const ActionResult& outcome);
void menuLoad(GuiContext& game);
int menuLoadAtBeginning(GuiContext& game);
void menuSave(GuiContext& game);
void menuQuit(GuiContext& game);


} // namespace kysppc
