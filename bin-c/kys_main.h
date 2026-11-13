#pragma once

namespace kysppc
{
class Game;
Game createGame(bool& phoneMode);
[[noreturn]] void requestQuit();

} // namespace kysppc
