// kys_event.h - 事件系统声明
// 对应 kys_event.pas

#pragma once

#include <string>
#include <vector>

namespace kysppc
{
struct GameStateView;
struct GameView;

// 事件指令
std::string readTalk(const GameView& game, int talknum);
int instruct_4(const GameStateView& state, int inum, int jump1, int jump2);
int instruct_16(const GameStateView& state, int rnum, int jump1, int jump2);
int instruct_20(const GameStateView& state, int jump1, int jump2);
void instruct_24();
int instruct_28(const GameStateView& state, int rnum, int e1, int e2, int jump1, int jump2);
int instruct_36(const GameStateView& state, int sexual, int jump1, int jump2);
int instruct_42(const GameStateView& state, int jump1, int jump2);
int instruct_55(const GameStateView& state, int en, int Value, int jump1, int jump2);
int instruct_60(const GameStateView& state, int snum, int en, int pic, int jump1, int jump2);
int instruct_61(const GameStateView& state, int jump1, int jump2);
int scriptValue(const GameStateView& state, int bit, int t, int x);
int cutRegion(int x);
bool haveMagic(const GameStateView& state, int person, int mnum, int lv);
void divideName(const std::string& fullname, std::string& surname, std::string& givenname);
std::string replaceStr(const std::string& s, const std::string& srch, const std::string& replace);
void setAttribute(int rnum, int selecttype, int modlevel, int minlevel, int maxlevel);

} // namespace kysppc
