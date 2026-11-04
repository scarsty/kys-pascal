#pragma once

#include <string>
struct GameRuntime;
std::string cp950toutf8(const char* str, int len = -1);
std::string utf8tocp950(const std::string& str);
std::string Simplified2Traditional(GameRuntime& game, const std::string& str);
std::string Traditional2Simplified(GameRuntime& game, const std::string& str);
std::string checkFileName(GameRuntime& game, const std::string& file);

int utf8follow(char c);
