// kys_event.h - 事件系统声明
// 对应 kys_event.pas

#pragma once

struct GameRuntime;
#include "kys_type.h"
#include <string>
#include <vector>

// 事件指令
void instruct_0(GameRuntime& game);
std::string ReadTalk(GameRuntime& game, int talknum);
void talk_1(GameRuntime& game, const std::string& talkstr, int headnum, int dismode);
void instruct_1(GameRuntime& game, int talknum, int headnum, int dismode);
void instruct_2(GameRuntime& game, int inum, int amount);
void ReArrangeItem(GameRuntime& game, int sort = 0);
void instruct_3(GameRuntime& game, std::vector<int> list);
int instruct_4(GameRuntime& game, int inum, int jump1, int jump2);
int instruct_6(GameRuntime& game, int battlenum, int jump1, int jump2, int getexp);
void instruct_8(GameRuntime& game, int musicnum);
void instruct_10(GameRuntime& game, int rnum);
void instruct_12(GameRuntime& game);
void instruct_13(GameRuntime& game);
void instruct_14(GameRuntime& game);
void instruct_15(GameRuntime& game);
int instruct_16(GameRuntime& game, int rnum, int jump1, int jump2);
void instruct_17(GameRuntime& game, std::vector<int> list);
int instruct_18(GameRuntime& game, int inum, int jump1, int jump2);
void instruct_19(GameRuntime& game, int x, int y);
int instruct_20(GameRuntime& game, int jump1, int jump2);
void instruct_21(GameRuntime& game, int rnum);
void instruct_22(GameRuntime& game);
void instruct_23(GameRuntime& game, int rnum, int Poison);
void instruct_24();
void instruct_25(GameRuntime& game, int x1, int y1, int x2, int y2);
void instruct_26(GameRuntime& game, int snum, int en, int add1, int add2, int add3);
void instruct_27(GameRuntime& game, int en, int beginpic, int endpic);
int instruct_28(GameRuntime& game, int rnum, int e1, int e2, int jump1, int jump2);
int instruct_29(GameRuntime& game, int rnum, int r1, int r2, int jump1, int jump2);
void instruct_30(GameRuntime& game, int x1, int y1, int x2, int y2);
int instruct_31(GameRuntime& game, int moneynum, int jump1, int jump2);
void instruct_32(GameRuntime& game, int inum, int amount);
void instruct_33(GameRuntime& game, int rnum, int magicnum, int dismode);
void instruct_34(GameRuntime& game, int rnum, int iq);
void instruct_35(GameRuntime& game, int rnum, int magiclistnum, int magicnum, int exp);
int instruct_36(GameRuntime& game, int sexual, int jump1, int jump2);
void instruct_37(GameRuntime& game, int Ethics);
void instruct_38(GameRuntime& game, int snum, int layernum, int oldpic, int newpic);
void instruct_39(GameRuntime& game, int snum);
void instruct_40(GameRuntime& game, int director);
void instruct_41(GameRuntime& game, int rnum, int inum, int amount);
int instruct_42(GameRuntime& game, int jump1, int jump2);
int instruct_43(GameRuntime& game, int inum, int jump1, int jump2);
void instruct_44(GameRuntime& game, int enum1, int beginpic1, int endpic1, int enum2, int beginpic2, int endpic2);
void instruct_44e(GameRuntime& game, int enum1, int beginpic1, int endpic1, int enum2, int beginpic2, int enum3, int beginpic3);
void instruct_45(GameRuntime& game, int rnum, int speed);
void instruct_46(GameRuntime& game, int rnum, int mp);
void instruct_47(GameRuntime& game, int rnum, int Attack);
void instruct_48(GameRuntime& game, int rnum, int hp);
void instruct_49(GameRuntime& game, int rnum, int MPpro);
int instruct_50(GameRuntime& game, std::vector<int> list);
void instruct_51(GameRuntime& game);
void instruct_52(GameRuntime& game);
void instruct_53(GameRuntime& game);
void instruct_54(GameRuntime& game);
int instruct_55(GameRuntime& game, int en, int Value, int jump1, int jump2);
void instruct_56(GameRuntime& game, int Repute);
void instruct_57(GameRuntime& game);
void instruct_58(GameRuntime& game);
void instruct_59(GameRuntime& game);
int instruct_60(GameRuntime& game, int snum, int en, int pic, int jump1, int jump2);
int instruct_61(GameRuntime& game, int jump1, int jump2);
void instruct_62(GameRuntime& game, int enum1, int beginpic1, int endpic1, int enum2, int beginpic2, int endpic2);
void EndAmi(GameRuntime& game);
void instruct_63(GameRuntime& game, int rnum, int sexual);
void instruct_64(GameRuntime& game);
void instruct_66(GameRuntime& game, int musicnum);
void instruct_67(GameRuntime& game, int Soundnum);
int e_GetValue(GameRuntime& game, int bit, int t, int x);
int CutRegion(int x);
int instruct_50e(GameRuntime& game, int code, int e1, int e2, int e3, int e4, int e5, int e6);
bool HaveMagic(GameRuntime& game, int person, int mnum, int lv);
void StudyMagic(GameRuntime& game, int rnum, int magicnum, int newmagicnum, int level, int dismode);
void DivideName(const std::string& fullname, std::string& surname, std::string& givenname);
std::string ReplaceStr(const std::string& S, const std::string& Srch, const std::string& Replace);
void NewTalk(GameRuntime& game, int headnum, int talknum, int namenum, int place, int showhead, int color, int frame, const std::string& content = "", const std::string& disname = "");
int EnterNumber(GameRuntime& game, int MinValue, int MaxValue, int x, int y, int Default = 0);
void SetAttribute(int rnum, int selecttype, int modlevel, int minlevel, int maxlevel);
