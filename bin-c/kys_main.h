#pragma once
#include <string>

namespace kysppc
{
struct TRole;
struct ActionResult;
// 程序入口
void run(bool phoneMode = false);
[[noreturn]] void requestQuit();

} // namespace kysppc
