#include "kys_campaign_legacy.h"
#include "kys_script_execution.h"
// kys_event.cpp - 事件系统实现
// 对应 kys_event.pas

#include "kys_event.h"
#include "kys_operations.h"
#include "kys_presentation.h"
#include "kys_script.h"
#include "kys_script_memory.h"
#include "kys_text.h"
#include "kys_content_io.h"
#include <chrono>

#include "PotConv.h"
#include "filefunc.h"
#include "kys_battle.h"
#include "mods/mod.h"

#include <algorithm>
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <format>
#include <stdexcept>
#include <string>
#include <vector>

namespace kysppc
{

// ---- 基本事件指令 ----

void instruct_0(ScriptExecution& game)
{
    game.presentationEvents.emplace_back(SceneRefreshEvent{});
    game.exploration.setRefresh(0);
}

std::string readTalk(const GameView& game, int talknum)
{

    if (talknum < 0 || talknum >= static_cast<int>(game.content.talkOffsets.size()))
        throw std::runtime_error("Invalid dialogue record");
    int offset = 0, len = 0;
    if (talknum == 0)
    {
        offset = 0;
        len = game.content.talkOffsets[0];
    }
    else
    {
        offset = game.content.talkOffsets[talknum - 1];
        len = game.content.talkOffsets[talknum] - offset;
    }
    if (offset < 0 || len < 0 || static_cast<size_t>(offset) + len > game.content.talkBytes.size())
        throw std::runtime_error("Invalid dialogue byte range");
    std::vector<uint8_t> buf(len + 1, 0);
    if (len) memcpy(buf.data(), game.content.talkBytes.data() + offset, len);
    for (int i = 0; i < len; i++)
    {
        if (buf[i])
        {
            buf[i] ^= 0xFF;
        }
    }
    auto str = PotConv::cp950tocp936((const char*)buf.data());
    return cp950toutf8((const char*)buf.data());
}

// Dialogue taps advance on release; holding confirm repeats after a deliberate pause.
// This state is local to dialogue waits so menus never auto-confirm.

void instruct_1(ScriptExecution& game, int talknum, int headnum, int dismode)
{
    game.presentationEvents.emplace_back(DialogueEvent{readTalk(game, talknum), headnum, dismode});
}

void instruct_2(ScriptExecution& game, int inum, int amount)
{
    game.campaign.changeItemQuantity(inum, amount);
    game.presentationEvents.emplace_back(ItemChangeEvent{inum, amount,
        cp950toutf8(game.state.items[inum].Name, sizeof(game.state.items[inum].Name)), game.state.location == 2});
}

void instruct_3(ScriptExecution& game, std::vector<int> list)
{
    const LegacyCampaignAccess legacy(game.campaign);
    if (list[0] == -2)
    {
        list[0] = game.state.currentScene;
    }
    if (list[1] == -2)
    {
        list[1] = game.state.currentEvent;
    }
    if (list[11] == -2)
    {
        list[11] = legacy.sceneEvents(list[0])[list[1]][9];
    }
    if (list[12] == -2)
    {
        list[12] = legacy.sceneEvents(list[0])[list[1]][10];
    }
    int prePic = legacy.sceneEvents(list[0])[list[1]][5];
    if (mods::active(game).clearPreviousEventTile(list[0], game.state.currentScene))
    {
        legacy.sceneTiles(list[0])[3][legacy.sceneEvents(list[0])[list[1]][10]][legacy.sceneEvents(list[0])[list[1]][9]] = -1;
    }
    for (int i = 0; i <= 10; i++)
    {
        if (list[2 + i] != -2)
        {
            legacy.sceneEvents(list[0])[list[1]][i] = list[2 + i];
        }
    }
    legacy.sceneTiles(list[0])[3][legacy.sceneEvents(list[0])[list[1]][10]][legacy.sceneEvents(list[0])[list[1]][9]] = list[1];
    if (list[0] == game.state.currentScene && prePic != legacy.sceneEvents(list[0])[list[1]][5])
    {
        game.exploration.setRefresh(1);
    }
}

int instruct_4(const GameStateView& state, int inum, int jump1, int jump2) { return (inum == state.currentItem) ? jump1 : jump2; }

void instruct_8(ScriptExecution& game, int musicnum) { game.exploration.setExitMusic(musicnum); }

void instruct_10(ScriptExecution& game, int rnum)
{
    for (const auto& item : game.campaign.addPartyMember(rnum))
        game.presentationEvents.emplace_back(ItemChangeEvent{item.Number, item.Amount,
            cp950toutf8(game.state.items[item.Number].Name, sizeof(game.state.items[item.Number].Name)), game.state.location == 2});
}

void instruct_12(ScriptExecution& game)
{
    const LegacyCampaignAccess legacy(game.campaign);
    for (int i = 0; i < 6; i++)
    {
        int rnum = legacy.party()[i];
        if (rnum >= 0 && !(legacy.role(rnum).Hurt > 33 || legacy.role(rnum).Poison > 0))
        {
            legacy.role(rnum).CurrentHP = legacy.role(rnum).MaxHP;
            legacy.role(rnum).CurrentMP = legacy.role(rnum).MaxMP;
            legacy.role(rnum).PhyPower = game.content.maxPhysicalPower;
            legacy.role(rnum).Hurt = std::max(0, (int)(legacy.role(rnum).Hurt - 33));
            legacy.role(rnum).Poison = std::max(0, (int)(legacy.role(rnum).Poison - 33));
        }
    }
}

void instruct_13(ScriptExecution& game)
{
    game.exploration.setRefresh(0);
    game.presentationEvents.emplace_back(ScreenFadeEvent{false});
}

void instruct_14(ScriptExecution& game)
{
    game.presentationEvents.emplace_back(ScreenFadeEvent{true});
}

void instruct_15(ScriptExecution& game)
{
    game.transfer.location = 4;
    game.presentationEvents.emplace_back(GameOverEvent{});
}

int instruct_16(const GameStateView& state, int rnum, int jump1, int jump2)
{
    return std::find(std::begin(state.teamList), std::end(state.teamList), rnum) != std::end(state.teamList) ? jump1 : jump2;
}

void instruct_17(ScriptExecution& game, std::vector<int> list)
{
    const LegacyCampaignAccess legacy(game.campaign);
    auto& state = game.state;
    if (list[0] == -2)
    {
        list[0] = state.currentScene;
    }
    legacy.sceneTiles(list[0])[list[1]][list[3]][list[2]] = list[4];
    if (list[0] == state.currentScene)
    {
        game.exploration.setRefresh(1);
    }
}

int instruct_18(ScriptExecution& game, int inum, int jump1, int jump2)
{
    const LegacyCampaignAccess legacy(game.campaign);
    for (int i = 0; i < game.content.maxItemAmount; i++)
    {
        if (legacy.inventory()[i].Number == inum)
        {
            return jump1;
        }
    }
    return jump2;
}

void instruct_19(ScriptExecution& game, int x, int y)
{
    game.exploration.setScenePosition(y, x);
    game.exploration.setCamera(y, x);
    game.exploration.setRefresh(0);
    game.presentationEvents.emplace_back(SceneRefreshEvent{});
}

int instruct_20(const GameStateView& state, int jump1, int jump2)
{
    for (int i = 0; i < 6; i++)
    {
        if (state.teamList[i] < 0)
        {
            return jump2;
        }
    }
    return jump1;
}

void instruct_21(ScriptExecution& game, int rnum) { game.campaign.removePartyMember(rnum); }

void instruct_22(ScriptExecution& game)
{
    const LegacyCampaignAccess legacy(game.campaign);

    for (int i = 0; i < 6; i++)
    {
        if (legacy.party()[i] >= 0)
        {
            legacy.role(legacy.party()[i]).CurrentMP = 0;
        }
    }
}

void instruct_23(ScriptExecution& game, int rnum, int poison) {
    const LegacyCampaignAccess legacy(game.campaign);
    legacy.role(rnum).UsePoi = poison;
}

void instruct_24() { }

void instruct_25(ScriptExecution& game, int x1, int y1, int x2, int y2)
{
    game.presentationEvents.emplace_back(SceneAnimationEvent{captureSceneImage(game.state), SceneAnimationKind::Camera, y1, x1, y2, x2});
    game.exploration.setCamera(y2, x2);
    game.exploration.setRefresh(0);
}

void instruct_26(ScriptExecution& game, int snum, int en, int add1, int add2, int add3)
{
    const LegacyCampaignAccess legacy(game.campaign);
    if (snum == -2)
    {
        snum = game.state.currentScene;
    }
    legacy.sceneEvents(snum)[en][2] += add1;
    legacy.sceneEvents(snum)[en][3] += add2;
    legacy.sceneEvents(snum)[en][4] += add3;
    if (snum == game.state.currentScene)
    {
        game.presentationEvents.emplace_back(SceneRefreshEvent{});
        game.exploration.setRefresh(0);
    }
}

void instruct_27(ScriptExecution& game, int en, int beginpic, int endpic)
{
    const LegacyCampaignAccess legacy(game.campaign);
    game.presentationEvents.emplace_back(SceneAnimationEvent{captureSceneImage(game.state), SceneAnimationKind::Pictures, 0, 0, 0, 0, {{en, beginpic, endpic, true}}});
    const int finalPicture = std::max(beginpic, endpic + 1);
    if (en == -1) game.exploration.setPicture(finalPicture / 2);
    else for (int i = 5; i <= 7; ++i) legacy.sceneEvents(game.state.currentScene)[en][i] = finalPicture;
}

int instruct_28(const GameStateView& state, int rnum, int e1, int e2, int jump1, int jump2)
{
    return (state.roles[rnum].Ethics >= e1 && state.roles[rnum].Ethics <= e2) ? jump1 : jump2;
}

int instruct_29(ScriptExecution& game, int rnum, int r1, int r2, int jump1, int jump2)
{
    const LegacyCampaignAccess legacy(game.campaign);
    return mods::active(game).attackRequirementMet(legacy.role(rnum).Attack, r1, r2) ? jump1 : jump2;
}

void instruct_30(ScriptExecution& game, int x1, int y1, int x2, int y2)
{
    game.presentationEvents.emplace_back(SceneAnimationEvent{captureSceneImage(game.state), SceneAnimationKind::Walk, y1, x1, y2, x2});
    if (x2 != x1) game.exploration.setFacing(x2 > x1 ? 1 : 2);
    if (y2 != y1) game.exploration.setFacing(y2 > y1 ? 3 : 0);
    game.exploration.setScenePosition(y2, x2); game.exploration.resetStep();
    game.exploration.setCamera(y2, x2);
    game.exploration.setPicture(2501 + game.state.sceneFacing * 7);
    game.exploration.setRefresh(0);
}

int instruct_31(ScriptExecution& game, int moneynum, int jump1, int jump2)
{
    const LegacyCampaignAccess legacy(game.campaign);
    for (int i = 0; i < game.content.maxItemAmount; i++)
    {
        if (legacy.inventory()[i].Number == game.content.moneyId && legacy.inventory()[i].Amount >= moneynum)
        {
            return jump1;
        }
    }
    return jump2;
}

void instruct_32(ScriptExecution& game, int inum, int amount) { game.campaign.changeItemQuantity(inum, amount); }

void instruct_33(ScriptExecution& game, int rnum, int magicnum, int dismode)
{
    const LegacyCampaignAccess legacy(game.campaign);
    game.campaign.learnMagic(rnum, magicnum);
    if (dismode == 0)
        game.presentationEvents.emplace_back(ScriptNoticeEvent{
            cp950toutf8(legacy.role(rnum).Name, sizeof(legacy.role(rnum).Name)), "學會",
            cp950toutf8(legacy.magic(magicnum).Name, sizeof(legacy.magic(magicnum).Name)), {}});
}

void instruct_34(ScriptExecution& game, int rnum, int iq)
{
    const LegacyCampaignAccess legacy(game.campaign);
    iq = std::min(iq, 100 - legacy.role(rnum).Aptitude);
    legacy.role(rnum).Aptitude += iq;
    if (iq > 0) game.presentationEvents.emplace_back(ScriptNoticeEvent{
        cp950toutf8(legacy.role(rnum).Name, sizeof(legacy.role(rnum).Name)), "資質增加", {}, iq});
}

void instruct_35(ScriptExecution& game, int rnum, int magiclistnum, int magicnum, int exp)
{
    const LegacyCampaignAccess legacy(game.campaign);

    if (magiclistnum < 0 || magiclistnum > 9)
    {
        for (int i = 0; i < 10; i++)
        {
            if (legacy.role(rnum).Magic[i] <= 0)
            {
                legacy.role(rnum).Magic[i] = magicnum;
                legacy.role(rnum).MagLevel[i] = exp;
                break;
            }
        }
    }
    else
    {
        legacy.role(rnum).Magic[magiclistnum] = magicnum;
        legacy.role(rnum).MagLevel[magiclistnum] = exp;
    }
}

int instruct_36(const GameStateView& state, int sexual, int jump1, int jump2)
{
    if (sexual > 255)
    {
        return (state.x50[0x7000] == 0) ? jump1 : jump2;
    }
    return (state.roles[0].Sexual == sexual) ? jump1 : jump2;
}

void instruct_37(ScriptExecution& game, int ethics)
{
    const LegacyCampaignAccess legacy(game.campaign);

    legacy.role(0).Ethics += ethics;
    if (legacy.role(0).Ethics > 100)
    {
        legacy.role(0).Ethics = 100;
    }
    if (legacy.role(0).Ethics < 0)
    {
        legacy.role(0).Ethics = 0;
    }
}

void instruct_38(ScriptExecution& game, int snum, int layernum, int oldpic, int newpic)
{
    const LegacyCampaignAccess legacy(game.campaign);
    if (snum == -2)
    {
        snum = game.state.currentScene;
    }
    for (int i1 = 0; i1 < 64; i1++)
    {
        for (int i2 = 0; i2 < 64; i2++)
        {
            if (legacy.sceneTiles(snum)[layernum][i1][i2] == oldpic)
            {
                legacy.sceneTiles(snum)[layernum][i1][i2] = newpic;
            }
        }
    }
    if (snum == game.state.currentScene)
    {
        game.presentationEvents.emplace_back(SceneRefreshEvent{});
        game.exploration.setRefresh(0);
    }
}

void instruct_39(ScriptExecution& game, int snum) {
    const LegacyCampaignAccess legacy(game.campaign);
    legacy.scene(snum).EnCondition = 0;
}

void instruct_40(ScriptExecution& game, int director)
{
    game.exploration.setFacing(director);
    game.exploration.setPicture(2500 + game.state.sceneFacing * 7 + 1);
    game.presentationEvents.emplace_back(SceneRefreshEvent{});
}

void instruct_41(ScriptExecution& game, int rnum, int inum, int amount) { game.campaign.changePersonalItemQuantity(rnum, inum, amount); }

int instruct_42(const GameStateView& state, int jump1, int jump2)
{
    for (int i = 0; i < 6; i++)
    {
        if (state.teamList[i] >= 0 && state.roles[state.teamList[i]].Sexual == 1)
        {
            return jump1;
        }
    }
    return jump2;
}

int instruct_43(ScriptExecution& game, int inum, int jump1, int jump2) { return instruct_18(game, inum, jump1, jump2); }

void instruct_44(ScriptExecution& game, int enum1, int beginpic1, int endpic1, int enum2, int beginpic2, int endpic2)
{
    const LegacyCampaignAccess legacy(game.campaign);
    if (enum1 == -1)
    {
        enum1 = game.state.currentEvent;
    }
    if (enum2 == -1)
    {
        enum2 = game.state.currentEvent;
    }
    legacy.sceneTiles(game.state.currentScene)[3][legacy.sceneEvents(game.state.currentScene)[enum1][10]][legacy.sceneEvents(game.state.currentScene)[enum1][9]] = enum1;
    legacy.sceneTiles(game.state.currentScene)[3][legacy.sceneEvents(game.state.currentScene)[enum2][10]][legacy.sceneEvents(game.state.currentScene)[enum2][9]] = enum2;
    game.presentationEvents.emplace_back(SceneAnimationEvent{captureSceneImage(game.state), SceneAnimationKind::Pictures, 0, 0, 0, 0, {{enum1, beginpic1, endpic1 - beginpic1 + beginpic1}, {enum2, beginpic2, endpic1 - beginpic1 + beginpic2}}});
    int count = std::max(0, endpic1 - beginpic1 + 1);
    legacy.sceneEvents(game.state.currentScene)[enum1][5] = beginpic1 + count;
    legacy.sceneEvents(game.state.currentScene)[enum2][5] = beginpic2 + count;
}

void instruct_44e(ScriptExecution& game, int enum1, int beginpic1, int endpic1, int enum2, int beginpic2, int enum3, int beginpic3)
{
    const LegacyCampaignAccess legacy(game.campaign);
    legacy.sceneTiles(game.state.currentScene)[3][legacy.sceneEvents(game.state.currentScene)[enum1][10]][legacy.sceneEvents(game.state.currentScene)[enum1][9]] = enum1;
    legacy.sceneTiles(game.state.currentScene)[3][legacy.sceneEvents(game.state.currentScene)[enum2][10]][legacy.sceneEvents(game.state.currentScene)[enum2][9]] = enum2;
    legacy.sceneTiles(game.state.currentScene)[3][legacy.sceneEvents(game.state.currentScene)[enum3][10]][legacy.sceneEvents(game.state.currentScene)[enum3][9]] = enum3;
    game.presentationEvents.emplace_back(SceneAnimationEvent{captureSceneImage(game.state), SceneAnimationKind::Pictures, 0, 0, 0, 0, {{enum1, beginpic1, endpic1 - beginpic1 + beginpic1}, {enum2, beginpic2, endpic1 - beginpic1 + beginpic2}, {enum3, beginpic3, endpic1 - beginpic1 + beginpic3}}});
    int count = std::max(0, endpic1 - beginpic1 + 1);
    legacy.sceneEvents(game.state.currentScene)[enum1][5] = beginpic1 + count;
    legacy.sceneEvents(game.state.currentScene)[enum2][5] = beginpic2 + count;
    legacy.sceneEvents(game.state.currentScene)[enum3][5] = beginpic3 + count;
}

void instruct_45(ScriptExecution& game, int rnum, int speed)
{
    const LegacyCampaignAccess legacy(game.campaign);
    legacy.role(rnum).Speed += speed;
    game.presentationEvents.emplace_back(ScriptNoticeEvent{
        cp950toutf8(legacy.role(rnum).Name, sizeof(legacy.role(rnum).Name)), "輕功增加", {}, speed});
}

void instruct_46(ScriptExecution& game, int rnum, int mp)
{
    const LegacyCampaignAccess legacy(game.campaign);
    legacy.role(rnum).MaxMP += mp;
    legacy.role(rnum).CurrentMP = legacy.role(rnum).MaxMP;
    game.presentationEvents.emplace_back(ScriptNoticeEvent{
        cp950toutf8(legacy.role(rnum).Name, sizeof(legacy.role(rnum).Name)), "內力增加", {}, mp});
}

void instruct_47(ScriptExecution& game, int rnum, int attack)
{
    const LegacyCampaignAccess legacy(game.campaign);
    legacy.role(rnum).Attack += attack;
    game.presentationEvents.emplace_back(ScriptNoticeEvent{
        cp950toutf8(legacy.role(rnum).Name, sizeof(legacy.role(rnum).Name)), "武力增加", {}, attack});
}

void instruct_48(ScriptExecution& game, int rnum, int hp)
{
    const LegacyCampaignAccess legacy(game.campaign);
    legacy.role(rnum).MaxHP += hp;
    legacy.role(rnum).CurrentHP = legacy.role(rnum).MaxHP;
    game.presentationEvents.emplace_back(ScriptNoticeEvent{
        cp950toutf8(legacy.role(rnum).Name, sizeof(legacy.role(rnum).Name)), "生命增加", {}, hp});
}

void instruct_49(ScriptExecution& game, int rnum, int mpProportion) {
    const LegacyCampaignAccess legacy(game.campaign);
     legacy.role(rnum).MPType = mpProportion; }

int instruct_50(ScriptExecution& game, std::vector<int> list)
{
    if (mods::active(game).instruction50UsesItemCheck(list[0]))
    {
        int p = 0;
        for (int i = 0; i < 5; i++)
        {
            p += instruct_18(game, list[i], 1, 0);
        }
        return (p == 5) ? list[5] : list[6];
    }
    return instruct_50e(game, list[0], list[1], list[2], list[3], list[4], list[5], list[6]);
}

void instruct_51(ScriptExecution& game) { instruct_1(game, game.content.softstarBeginTalk + game.random.next() % game.content.softstarNumTalk, 0x72, 0); }

void instruct_52(ScriptExecution& game)
{
    const LegacyCampaignAccess legacy(game.campaign);
    game.presentationEvents.emplace_back(ScriptNoticeEvent{{}, "你的品德指數為：", {}, legacy.role(0).Ethics});
}

void instruct_53(ScriptExecution& game)
{
    const LegacyCampaignAccess legacy(game.campaign);
    game.presentationEvents.emplace_back(ScriptNoticeEvent{{}, "你的聲望指數為：", {}, legacy.role(0).Repute});
}

void instruct_54(ScriptExecution& game)
{
    const LegacyCampaignAccess legacy(game.campaign);

    for (int i = 0; i <= 100; i++)
    {
        legacy.scene(i).EnCondition = 0;
    }
    legacy.scene(2).EnCondition = 2;
    legacy.scene(38).EnCondition = 2;
    legacy.scene(75).EnCondition = 1;
    legacy.scene(80).EnCondition = 1;
}

int instruct_55(const GameStateView& state, int en, int Value, int jump1, int jump2)
{
    return (state.sceneEvents[state.currentScene][en][2] == Value) ? jump1 : jump2;
}

void instruct_56(ScriptExecution& game, int repute)
{
    const LegacyCampaignAccess legacy(game.campaign);
    legacy.role(0).Repute += repute;
    if (legacy.role(0).Repute > 200 && legacy.role(0).Repute - repute <= 200)
    {
        std::vector<int> list = { 70, 11, 0, 11, 0x3A4, -1, -1, 0x1F20, 0x1F20, 0x1F20, 0, 18, 21 };
        instruct_3(game, list);
    }
}

void instruct_57(ScriptExecution& game)
{
    instruct_27(game, -1, 3832 * 2, 3844 * 2);
    instruct_44e(game, 2, 3845 * 2, 3873 * 2, 3, 3874 * 2, 4, 3903 * 2);
}

void instruct_59(ScriptExecution& game)
{
    const LegacyCampaignAccess legacy(game.campaign);

    for (int i = 1; i < 6; i++)
    {
        legacy.party()[i] = -1;
    }
}

int instruct_60(const GameStateView& state, int snum, int en, int pic, int jump1, int jump2)
{
    if (snum == -2)
    {
        snum = state.currentScene;
    }
    if (state.sceneEvents[snum][en][5] == pic || state.sceneEvents[snum][en][6] == pic || state.sceneEvents[snum][en][7] == pic)
    {
        return jump1;
    }
    return jump2;
}

int instruct_61(const GameStateView& state, int jump1, int jump2)
{
    for (int i = 11; i <= 24; i++)
    {
        if (state.sceneEvents[state.currentScene][i][5] != 4664)
        {
            return jump2;
        }
    }
    return jump1;
}

void instruct_62(ScriptExecution& game, int enum1, int beginpic1, int endpic1, int enum2, int beginpic2, int endpic2)
{
    game.exploration.setPicture(-1);
    instruct_44(game, enum1, beginpic1, endpic1, enum2, beginpic2, endpic2);
    game.transfer.location = 3;
    endAmi(game);
}

void endAmi(ScriptExecution& game)
{
    instruct_14(game);
    game.presentationEvents.emplace_back(EndingEvent{filefunc::readFileToString(game.content.appPath + "list/end.txt")});
}

void instruct_63(ScriptExecution& game, int rnum, int sexual) {
    const LegacyCampaignAccess legacy(game.campaign);
     legacy.role(rnum).Sexual = sexual; }

void instruct_66(ScriptExecution& game, int musicnum)
{
    game.presentationEvents.emplace_back(MusicEvent{musicnum});
}

void instruct_67(ScriptExecution& game, int soundNumber)
{
    game.presentationEvents.emplace_back(SoundEvent{soundNumber});
}

int scriptValue(const GameStateView& state, int bit, int t, int x)
{
    return (t & (1 << bit)) ? state.x50[x] : x;
}

int cutRegion(int x)
{
    if (x >= 0x8000 || x < -0x8000)
    {
        return (x + 0x8000) % 0x10000 - 0x8000;
    }
    return x;
}

int instruct_50e(ScriptExecution& game, int code, int e1, int e2, int e3, int e4, int e5, int e6)
{
    const LegacyCampaignAccess legacy(game.campaign);
    ScriptMemoryView memory(game.scripts, game.campaign, game.battle);
    auto battleInput = game.battle.execution(game, game.scripts.view().scriptContinuation.frames.size());
    int t1, i, len, i1, i2, x, y, w, h, w1, h1;
    char *p, *p1, *p2;
    std::string str, word, word1;
    switch (code)
    {
    case 0: memory.word(e1) = e2; break;
    case 1:
        t1 = cutRegion(e3 + scriptValue(game.state, 0, e1, e4));
        memory.word(t1) = scriptValue(game.state, 1, e1, e5);
        if (e2 == 1)
        {
            memory.word(t1) &= 0xFF;
        }
        break;
    case 2:
        t1 = cutRegion(e3 + scriptValue(game.state, 0, e1, e4));
        memory.word(e5) = memory.word(t1);
        if (e2 == 1)
        {
            memory.word(t1) &= 0xFF;
        }
        break;
    case 3:
    {
        t1 = scriptValue(game.state, 0, e1, e5);
        switch (e2)
        {
        case 0: memory.word(e3) = memory.word(e4) + t1; break;
        case 1: memory.word(e3) = memory.word(e4) - t1; break;
        case 2: memory.word(e3) = memory.word(e4) * t1; break;
        case 3:
            if (t1)
            {
                memory.word(e3) = memory.word(e4) / t1;
            }
            break;
        case 4:
            if (t1)
            {
                memory.word(e3) = memory.word(e4) % t1;
            }
            break;
        case 5:
            if (t1)
            {
                memory.word(e3) = (uint16_t)memory.word(e4) / t1;
            }
            break;
        }
    }
    break;
    case 4:
    {
        memory.word(0x7000) = 0;
        t1 = scriptValue(game.state, 0, e1, e4);
        bool ok = false;
        switch (e2)
        {
        case 0: ok = (memory.word(e3) < t1); break;
        case 1: ok = (memory.word(e3) <= t1); break;
        case 2: ok = (memory.word(e3) == t1); break;
        case 3: ok = (memory.word(e3) != t1); break;
        case 4: ok = (memory.word(e3) >= t1); break;
        case 5: ok = (memory.word(e3) > t1); break;
        case 6: ok = true; break;
        case 7: ok = false; break;
        }
        if (!ok)
        {
            memory.word(0x7000) = 1;
        }
    }
    break;
    case 5: memory.clear(); break;
    case 8:
    {    // Read talk to string
        t1 = scriptValue(game.state, 0, e1, e2);
        len = 0;
        int offset = 0;
        if (t1 == 0)
        {
            offset = 0;
            len = game.content.talkOffsets[0];
        }
        else
        {
            offset = game.content.talkOffsets[t1 - 1];
            len = game.content.talkOffsets[t1] - offset;
        }
        p = memory.bytes(e3);
        for (i = 0; i < len - 1; i++)
        {
            p[i] = game.content.talkBytes[offset + i] ^ 0xFF;
        }
        p[len - 1] = 0;
    }
    break;
    case 9:
    {    // Format the string
        e4 = scriptValue(game.state, 0, e1, e4);
        p = memory.bytes(e2);
        p1 = memory.bytes(e3);
        str = std::string(p1);
        char buf[256];
        snprintf(buf, sizeof(buf), str.c_str(), e4);
        str = buf;
        memcpy(p, str.c_str(), str.size() + 1);
    }
    break;
    case 10:
    {    // Get the length of a string
        p = memory.bytes(e1);
        memory.word(e2) = (int16_t)strlen(p);
    }
    break;
    case 11:
    {    // Combine 2 strings
        p = memory.bytes(e1);
        p1 = memory.bytes(e2);
        int len1 = (int)strlen(p1);
        memcpy(p, p1, len1);
        p += len1;
        if (len1 % 2 == 1)
        {
            *p = 0x20;
            p++;
        }
        p1 = memory.bytes(e3);
        int len2 = (int)strlen(p1);
        memcpy(p, p1, len2 + 1);
    }
    break;
    case 12:
    {    // Build a string with spaces
        e3 = scriptValue(game.state, 0, e1, e3);
        p = memory.bytes(e2);
        for (i = 0; i <= e3 / 2; i++)
        {
            *p = ' ';
            p++;
        }
        *p = 0;
    }
    break;
    case 16:
    {
        e3 = scriptValue(game.state, 0, e1, e3);
        e4 = scriptValue(game.state, 1, e1, e4);
        e5 = scriptValue(game.state, 2, e1, e5);
        if (e3 >= 0)
        {
            if (auto* field = memory.recordWord(e2, e3, e4)) *field = e5;
        }
    }
    break;
    case 17:
    {
        e3 = scriptValue(game.state, 0, e1, e3);
        e4 = scriptValue(game.state, 1, e1, e4);
        if (e3 >= 0)
        {
            if (auto* field = memory.recordWord(e2, e3, e4)) memory.word(e5) = *field;
        }
    }
    break;
    case 18:
    {
        e2 = scriptValue(game.state, 0, e1, e2);
        e3 = scriptValue(game.state, 1, e1, e3);
        legacy.party()[e2] = e3;
    }
    break;
    case 19:
    {
        e2 = scriptValue(game.state, 0, e1, e2);
        memory.word(e3) = legacy.party()[e2];
    }
    break;
    case 20:
    {
        e2 = scriptValue(game.state, 0, e1, e2);
        memory.word(e3) = 0;
        for (i = 0; i < game.content.maxItemAmount; i++)
        {
            if (legacy.inventory()[i].Number == e2)
            {
                memory.word(e3) = legacy.inventory()[i].Amount;
                break;
            }
        }
    }
    break;
    case 21:
    {
        e2 = scriptValue(game.state, 0, e1, e2);
        e3 = scriptValue(game.state, 1, e1, e3);
        e4 = scriptValue(game.state, 2, e1, e4);
        e5 = scriptValue(game.state, 3, e1, e5);
        legacy.sceneEvents(e2)[e3][e4] = e5;
    }
    break;
    case 22:
    {
        e2 = scriptValue(game.state, 0, e1, e2);
        e3 = scriptValue(game.state, 1, e1, e3);
        e4 = scriptValue(game.state, 2, e1, e4);
        memory.word(e5) = legacy.sceneEvents(e2)[e3][e4];
    }
    break;
    case 23:
    {
        e2 = scriptValue(game.state, 0, e1, e2);
        e3 = scriptValue(game.state, 1, e1, e3);
        e4 = scriptValue(game.state, 2, e1, e4);
        e5 = scriptValue(game.state, 3, e1, e5);
        e6 = scriptValue(game.state, 4, e1, e6);
        legacy.sceneTiles(e2)[e3][e5][e4] = e6;
    }
    break;
    case 24:
    {
        e2 = scriptValue(game.state, 0, e1, e2);
        e3 = scriptValue(game.state, 1, e1, e3);
        e4 = scriptValue(game.state, 2, e1, e4);
        e5 = scriptValue(game.state, 3, e1, e5);
        memory.word(e6) = legacy.sceneTiles(e2)[e3][e5][e4];
    }
    break;
    case 25:
    {    // Write memory by address
        e5 = scriptValue(game.state, 0, e1, e5);
        e6 = scriptValue(game.state, 1, e1, e6);
        t1 = (uint16_t)e3 + (uint16_t)e4 * 0x10000 + (uint16_t)e6;
        i = (uint16_t)e3 + (uint16_t)e4 * 0x10000;
        switch (t1)
        {
        case legacyAddress::sceneX: game.exploration.setScenePosition(e5, game.state.sceneY); break;
        case legacyAddress::sceneY: game.exploration.setScenePosition(game.state.sceneX, e5); break;
        }
        switch (i)
        {
        case legacyAddress::inventory:
            if (e6 % 4 <= 1)
            {
                legacy.inventory()[e6 / 4].Number = e5;
            }
            else
            {
                legacy.inventory()[e6 / 4].Amount = e5;
            }
            break;
        case legacyAddress::palette:
            game.presentationEvents.emplace_back(PaletteWriteEvent{e6, e5});
            break;
        case legacyAddress::scene:
            game.exploration.setScene(e5);
            break;
        }
    }
    break;
    case 26:
    {    // Read memory by address
        e6 = scriptValue(game.state, 0, e1, e6);
        t1 = (uint16_t)e3 + (uint16_t)e4 * 0x10000 + (uint16_t)e6;
        i = (uint16_t)e3 + (uint16_t)e4 * 0x10000;
        switch (t1)
        {
        case legacyAddress::scene: memory.word(e5) = game.state.currentScene; break;
        case legacyAddress::sceneX: memory.word(e5) = game.state.sceneX; break;
        case legacyAddress::sceneY: memory.word(e5) = game.state.sceneY; break;
        case legacyAddress::worldX: memory.word(e5) = game.state.worldX; break;
        case legacyAddress::worldY: memory.word(e5) = game.state.worldY; break;
        case legacyAddress::alwaysOne: memory.word(e5) = 1; break;
        case legacyAddress::facing: memory.word(e5) = game.state.sceneFacing; break;
        case legacyAddress::scriptWord: memory.word(e5) = memory.word(28100); break;
        case legacyAddress::aimX: memory.word(e5) = game.state.battleAimX; break;
        case legacyAddress::aimY: memory.word(e5) = game.state.battleAimY; break;
        case legacyAddress::clock: memory.word(e5) = std::chrono::duration_cast<std::chrono::milliseconds>(std::chrono::steady_clock::now() - game.clockOrigin).count() / 55 % 65536; break;
        }
        if (t1 - legacyAddress::inventory >= 0 && t1 - legacyAddress::inventory < 800)
        {
            i = t1 - legacyAddress::inventory;
            if (i % 4 <= 1)
            {
                memory.word(e5) = legacy.inventory()[i / 4].Number;
            }
            else
            {
                memory.word(e5) = legacy.inventory()[i / 4].Amount;
            }
        }
        if (t1 >= legacyAddress::battleField && t1 < legacyAddress::battleFieldEnd)
        {
            i = (t1 - legacyAddress::battleField) / 2;
            memory.word(e5) = game.state.battleField[2][i % 64][i / 64];
        }
    }
    break;
    case 27:
    {    // Read name to string
        e3 = scriptValue(game.state, 0, e1, e3);
        p = memory.bytes(e4);
        if (e3 >= 0)
        {
            p1 = const_cast<char*>(memory.recordName(e2, e3));
            len = std::min(10, (int)strlen(p1));
            memcpy(p, p1, len);
            p += len;
            if (len % 2 == 1)
            {
                *p = 0x20;
                p++;
            }
            *p = 0;
        }
    }
    break;
    case 28: memory.word(e1) = memory.word(28005); break;
    case 29:
    {    // Select aim
        e2 = scriptValue(game.state, 0, e1, e2);
        e3 = scriptValue(game.state, 1, e1, e3);
        memory.word(e4) = game.state.battleField[2][game.state.battleAimX][game.state.battleAimY];
    }
    break;
    case 30:
    {    // Read battle properties
        e2 = scriptValue(game.state, 0, e1, e2);
        e3 = scriptValue(game.state, 1, e1, e3);
        memory.word(e4) = memory.battleWord(e2, e3);
    }
    break;
    case 31:
    {    // Write battle properties
        e2 = scriptValue(game.state, 0, e1, e2);
        e3 = scriptValue(game.state, 1, e1, e3);
        e4 = scriptValue(game.state, 2, e1, e4);
        memory.battleWord(e2, e3) = e4;
    }
    break;
    case 32:
    {
        e3 = scriptValue(game.state, 0, e1, e3);
        return 655360 * (e3 + 1) + memory.word(e2);
    }
    case 33:
    {    // Draw a string
        e3 = scriptValue(game.state, 0, e1, e3);
        e4 = scriptValue(game.state, 1, e1, e4);
        e5 = scriptValue(game.state, 2, e1, e5);
        p = memory.bytes(e2);
        p1 = p;
        i = 0;
        x = e3;
        y = e4;
        w = 0;
        while ((uint8_t)*p > 0)
        {
            if ((uint8_t)*p == 0x2A)
            {
                *p = 0;
                game.presentationEvents.emplace_back(ScriptTextEvent{cp950toutf8(p1), e3 - 2, e4 + 22 * i - 3, e5 & 0xFF, (e5 & 0xFF00) << 8});
                i++;
                p1 = p + 1;
                w1 = (int)strlen(p1) * 11;
                if (w1 > w)
                {
                    w = w1;
                }
            }
            p++;
        }
        game.presentationEvents.emplace_back(ScriptTextEvent{cp950toutf8(p1), e3 - 2, e4 + 22 * i - 3, e5 & 0xFF, (e5 & 0xFF00) << 8});
        w1 = (int)strlen(p1) * 11;
        if (w1 > w)
        {
            w = w1;
        }
    }
    break;
    case 34:
    {
        e2 = scriptValue(game.state, 0, e1, e2);
        e3 = scriptValue(game.state, 1, e1, e3);
        e4 = scriptValue(game.state, 2, e1, e4);
        e5 = scriptValue(game.state, 3, e1, e5);
        game.presentationEvents.emplace_back(ScriptRectangleEvent{e2, e3, e4, e5});
        //UpdateScreen(screen, e2, e3, e4 + 1, e5 + 1);
    }
    break;
    case 37:
    {
        e2 = scriptValue(game.state, 0, e1, e2);
        game.presentationEvents.emplace_back(DelayEvent{e2});
    }
    break;
    case 38:
    {
        e2 = scriptValue(game.state, 0, e1, e2);
        memory.word(e3) = game.random.next() % e2;
    }
    break;
    case 41:
    {    // Draw a picture
        e3 = scriptValue(game.state, 0, e1, e3);
        e4 = scriptValue(game.state, 1, e1, e4);
        e5 = scriptValue(game.state, 2, e1, e5);
        game.presentationEvents.emplace_back(ScriptPictureEvent{e2, e5, e3, e4,
            mods::active(game).eventUsesWorldPictures(game.state.location, game.state.currentEvent)});
    }
    break;
    case 42:
    {    // Change position on world map
        e2 = scriptValue(game.state, 0, e1, e2);
        e3 = scriptValue(game.state, 0, e1, e3);
        game.exploration.setWorldPosition(e3, e2);
    }
    break;
    case 43:
    {    // Call another event
        e2 = scriptValue(game.state, 0, e1, e2);
        e3 = scriptValue(game.state, 1, e1, e3);
        e4 = scriptValue(game.state, 2, e1, e4);
        e5 = scriptValue(game.state, 3, e1, e5);
        e6 = scriptValue(game.state, 4, e1, e6);
        memory.word(0x7100) = e3;
        memory.word(0x7101) = e4;
        memory.word(0x7102) = e5;
        memory.word(0x7103) = e6;
        if (e2 == 202)
        {
            if (e5 == 0)
            {
                instruct_2(game, e3, e4);
            }
            else
            {
                instruct_32(game, e3, e4);
            }
        }
        else if (e2 == 201)
        {
            newTalk(game, e3, e4, e5, e6 % 100, (e6 % 100) / 10, e6 / 100, 0);
        }
        else
        {
            game.transfer.invocation = ScriptInvocation{e2};
        }
    }
    break;
    case 44:
    {    // Play animation
        e2 = scriptValue(game.state, 0, e1, e2);
        e3 = scriptValue(game.state, 1, e1, e3);
        e4 = scriptValue(game.state, 2, e1, e4);
        game.battle.prepareBattleActionAnimation(battleInput, e2, e3);
        game.battle.emitBattleEffect(battleInput, e2, e4);
    }
    break;
    case 45:
    {    // Show values
        e2 = scriptValue(game.state, 0, e1, e2);
        game.battle.emitBattleNumbers(battleInput, e2);
    }
    break;
    case 46:
    {    // Set effect layer
        e2 = scriptValue(game.state, 0, e1, e2);
        e3 = scriptValue(game.state, 1, e1, e3);
        e4 = scriptValue(game.state, 2, e1, e4);
        e5 = scriptValue(game.state, 3, e1, e5);
        e6 = scriptValue(game.state, 4, e1, e6);
        LegacyBattleAccess(game.battle).markRectangle(e2, e3, e2 + e4 - 1, e3 + e5 - 1, e6);
    }
    break;
    case 47: break;    // No need to re-set the pic
    case 48:
    {    // Show some parameters (debug)
        str = "";
        for (i = e1; i < e1 + e2; i++)
        {
            str += "x" + std::to_string(i) + "=" + std::to_string(memory.word(i)) + "\n";
        }
        game.presentationEvents.emplace_back(DialogueEvent{std::move(str)});
    }
    break;
    case 49: break;    // In PE files, you can't call any procedure as your wish
    case 52:
    {    // Judge someone grasp some magic
        e2 = scriptValue(game.state, 0, e1, e2);
        e3 = scriptValue(game.state, 1, e1, e3);
        e4 = scriptValue(game.state, 2, e1, e4);
        memory.word(0x7000) = 1;
        if (haveMagic(game.state, e2, e3, e4))
        {
            memory.word(0x7000) = 0;
        }
    }
    break;
    case 60: break;
    default: break;
    }
    return 0;
}

bool haveMagic(const GameStateView& state, int person, int mnum, int lv)
{
    for (int i = 0; i < 10; i++)
    {
        if (state.roles[person].Magic[i] == mnum && state.roles[person].MagLevel[i] >= lv)
        {
            return true;
        }
    }
    return false;
}

void studyMagic(ScriptExecution& game, int rnum, int magicnum, int newmagicnum, int level, int dismode)
{
    instruct_33(game, rnum, newmagicnum, dismode);
}

void divideName(const std::string& fullname, std::string& surname, std::string& givenname)
{
    if (fullname.size() >= 3 && (uint8_t)fullname[0] >= 0x80)
    {
        int fl = utf8follow(fullname[0]);
        surname = fullname.substr(0, fl);
        givenname = fullname.substr(fl);
    }
    else
    {
        surname = fullname;
        givenname = "";
    }
}

std::string replaceStr(const std::string& s, const std::string& srch, const std::string& replace)
{
    std::string result = s;
    size_t pos = 0;
    while ((pos = result.find(srch, pos)) != std::string::npos)
    {
        result.replace(pos, srch.size(), replace);
        pos += replace.size();
    }
    return result;
}

void newTalk(ScriptExecution& game, int headnum, int talknum, int namenum, int place, int showhead, int color, int frame, const std::string& content, const std::string& disname)
{
    const LegacyCampaignAccess legacy(game.campaign);
    std::string text = content;
    if (text.empty())
    {
        if (talknum >= 0) text = readTalk(game, talknum);
        else if (talknum >= -32767) text = reinterpret_cast<const char*>(&game.state.x50[-talknum]);
    }
    std::string name = disname;
    if (name.empty())
    {
        if (namenum > 0) name = readTalk(game, namenum);
        if (namenum == -2)
        {
            const int portrait = headnum >= 412 && headnum <= 429 ? 0 : headnum;
            for (int role = 0; role < game.state.roleCount; ++role)
                if (legacy.role(role).HeadNum == portrait || (role == 0 && portrait == 0))
                {
                    name = cp950toutf8(legacy.role(role).Name, sizeof(legacy.role(role).Name));
                    break;
                }
        }
    }
    text = replaceStr(text, "&&", cp950toutf8(legacy.role(0).Name, sizeof(legacy.role(0).Name)));
    text = replaceStr(replaceStr(text, "$$", ""), "%%", "");
    game.presentationEvents.emplace_back(ExtendedDialogueEvent{std::move(text), std::move(name), headnum, place, showhead, color, frame});
}

void setAttribute(int rnum, int selecttype, int modlevel, int minlevel, int maxlevel)
{
    // 留空 - 原始Pascal中也注释了实现
}

} // namespace kysppc
