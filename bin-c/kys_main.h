#pragma once
#include <string>

namespace kysppc
{
struct GuiContext;
class GuiResources;
struct TRole;
struct ActionResult;
// 程序入口
void run(bool phoneMode = false);
[[noreturn]] void requestQuit();
void setModVersion(GuiContext& game);
void readFiles(GuiContext& game);


} // namespace kysppc
