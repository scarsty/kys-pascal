#pragma once

#include <string>
#include "SimpleCC.h"

namespace kysppc
{
struct GameView;
struct ChineseConversion
{
    SimpleCC sccS2T, sccT2S;
    bool sccS2TLoaded = false, sccT2SLoaded = false;
    std::string toTraditional(const GameView& game, const std::string& str);
    std::string toSimplified(const GameView& game, const std::string& str);
};
std::string cp950toutf8(const char* str, int len = -1);
std::string utf8tocp950(const std::string& str);
std::string checkFileName(const GameView& game, const std::string& file);

int utf8follow(char c);

} // namespace kysppc
