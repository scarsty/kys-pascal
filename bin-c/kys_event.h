// kys_event.h - 事件系统声明
// 对应 kys_event.pas

#pragma once

#include <string>
#include <vector>

namespace kysppc
{
struct GameState;
struct GameStateView;
struct ScriptExecution;
struct GameView;

// 事件指令
void instruct_0(ScriptExecution& game);
std::string readTalk(const GameView& game, int talknum);
void instruct_1(ScriptExecution& game, int talknum, int headnum, int dismode);
void instruct_2(ScriptExecution& game, int inum, int amount);
void instruct_3(ScriptExecution& game, std::vector<int> list);
int instruct_4(const GameStateView& state, int inum, int jump1, int jump2);
void instruct_8(ScriptExecution& game, int musicnum);
void instruct_10(ScriptExecution& game, int rnum);
void instruct_12(ScriptExecution& game);
void instruct_13(ScriptExecution& game);
void instruct_14(ScriptExecution& game);
void instruct_15(ScriptExecution& game);
int instruct_16(const GameStateView& state, int rnum, int jump1, int jump2);
void instruct_17(ScriptExecution& game, std::vector<int> list);
int instruct_18(ScriptExecution& game, int inum, int jump1, int jump2);
void instruct_19(ScriptExecution& game, int x, int y);
int instruct_20(const GameStateView& state, int jump1, int jump2);
void instruct_21(ScriptExecution& game, int rnum);
void instruct_22(ScriptExecution& game);
void instruct_23(ScriptExecution& game, int rnum, int poison);
void instruct_24();
void instruct_25(ScriptExecution& game, int x1, int y1, int x2, int y2);
void instruct_26(ScriptExecution& game, int snum, int en, int add1, int add2, int add3);
void instruct_27(ScriptExecution& game, int en, int beginpic, int endpic);
int instruct_28(const GameStateView& state, int rnum, int e1, int e2, int jump1, int jump2);
int instruct_29(ScriptExecution& game, int rnum, int r1, int r2, int jump1, int jump2);
void instruct_30(ScriptExecution& game, int x1, int y1, int x2, int y2);
int instruct_31(ScriptExecution& game, int moneynum, int jump1, int jump2);
void instruct_32(ScriptExecution& game, int inum, int amount);
void instruct_33(ScriptExecution& game, int rnum, int magicnum, int dismode);
void instruct_34(ScriptExecution& game, int rnum, int iq);
void instruct_35(ScriptExecution& game, int rnum, int magiclistnum, int magicnum, int exp);
int instruct_36(const GameStateView& state, int sexual, int jump1, int jump2);
void instruct_37(ScriptExecution& game, int ethics);
void instruct_38(ScriptExecution& game, int snum, int layernum, int oldpic, int newpic);
void instruct_39(ScriptExecution& game, int snum);
void instruct_40(ScriptExecution& game, int director);
void instruct_41(ScriptExecution& game, int rnum, int inum, int amount);
int instruct_42(const GameStateView& state, int jump1, int jump2);
int instruct_43(ScriptExecution& game, int inum, int jump1, int jump2);
void instruct_44(ScriptExecution& game, int enum1, int beginpic1, int endpic1, int enum2, int beginpic2, int endpic2);
void instruct_44e(ScriptExecution& game, int enum1, int beginpic1, int endpic1, int enum2, int beginpic2, int enum3, int beginpic3);
void instruct_45(ScriptExecution& game, int rnum, int speed);
void instruct_46(ScriptExecution& game, int rnum, int mp);
void instruct_47(ScriptExecution& game, int rnum, int attack);
void instruct_48(ScriptExecution& game, int rnum, int hp);
void instruct_49(ScriptExecution& game, int rnum, int mpProportion);
int instruct_50(ScriptExecution& game, std::vector<int> list);
void instruct_51(ScriptExecution& game);
void instruct_52(ScriptExecution& game);
void instruct_53(ScriptExecution& game);
void instruct_54(ScriptExecution& game);
int instruct_55(const GameStateView& state, int en, int Value, int jump1, int jump2);
void instruct_56(ScriptExecution& game, int repute);
void instruct_57(ScriptExecution& game);
void instruct_59(ScriptExecution& game);
int instruct_60(const GameStateView& state, int snum, int en, int pic, int jump1, int jump2);
int instruct_61(const GameStateView& state, int jump1, int jump2);
void instruct_62(ScriptExecution& game, int enum1, int beginpic1, int endpic1, int enum2, int beginpic2, int endpic2);
void endAmi(ScriptExecution& game);
void instruct_63(ScriptExecution& game, int rnum, int sexual);
void instruct_66(ScriptExecution& game, int musicnum);
void instruct_67(ScriptExecution& game, int soundNumber);
int scriptValue(const GameStateView& state, int bit, int t, int x);
int cutRegion(int x);
int instruct_50e(ScriptExecution& game, int code, int e1, int e2, int e3, int e4, int e5, int e6);
bool haveMagic(const GameStateView& state, int person, int mnum, int lv);
void studyMagic(ScriptExecution& game, int rnum, int magicnum, int newmagicnum, int level, int dismode);
void divideName(const std::string& fullname, std::string& surname, std::string& givenname);
std::string replaceStr(const std::string& s, const std::string& srch, const std::string& replace);
void newTalk(ScriptExecution& game, int headnum, int talknum, int namenum, int place, int showhead, int color, int frame, const std::string& content = "", const std::string& disname = "");
void setAttribute(int rnum, int selecttype, int modlevel, int minlevel, int maxlevel);

} // namespace kysppc
