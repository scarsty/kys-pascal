// kys_event.h - 事件系统声明
// 对应 kys_event.pas

#pragma once

#include <string>
#include <vector>

namespace kysppc
{
struct ScriptView;
struct ScriptStateView;


// 事件指令
std::string readTalk(const ScriptView& game, int talknum);
int instruct_4(ScriptStateView state, int inum, int jump1, int jump2);
int instruct_16(ScriptStateView state, int rnum, int jump1, int jump2);
int instruct_20(ScriptStateView state, int jump1, int jump2);
void instruct_24();
int instruct_28(ScriptStateView state, int rnum, int e1, int e2, int jump1, int jump2);
int instruct_36(ScriptStateView state, int sexual, int jump1, int jump2);
int instruct_42(ScriptStateView state, int jump1, int jump2);
int instruct_55(ScriptStateView state, int en, int Value, int jump1, int jump2);
int instruct_60(ScriptStateView state, int snum, int en, int pic, int jump1, int jump2);
int instruct_61(ScriptStateView state, int jump1, int jump2);
int scriptValue(ScriptStateView state, int bit, int t, int x);
int cutRegion(int x);
bool haveMagic(ScriptStateView state, int person, int mnum, int lv);
void divideName(const std::string& fullname, std::string& surname, std::string& givenname);
std::string replaceStr(const std::string& s, const std::string& srch, const std::string& replace);
void setAttribute(int rnum, int selecttype, int modlevel, int minlevel, int maxlevel);

} // namespace kysppc
