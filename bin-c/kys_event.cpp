#include "kys_campaign.h"
#include "kys_script_campaign.h"
#include "kys_rule_execution.h"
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

void ScriptMachine::instruct_0()
{
    events_->emplace_back(SceneRefreshEvent{});
    exploration_->setRefresh(0);
}

std::string readTalk(const ScriptView& game, int talknum)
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

void ScriptMachine::instruct_1(int talknum, int headnum, int dismode)
{
    events_->emplace_back(DialogueEvent{readTalk(inputs(), talknum), headnum, dismode});
}

void ScriptMachine::instruct_2(int inum, int amount)
{
    campaign_->changeItemQuantity(inum, amount);
    events_->emplace_back(ItemChangeEvent{inum, amount,
        cp950toutf8(inputs().state.campaign.items[inum].Name, sizeof(inputs().state.campaign.items[inum].Name)), inputs().state.control.location == 2});
}

void ScriptMachine::instruct_3(std::vector<int> list)
{
    const ScriptCampaignAccess records((*campaign_));
    if (list[0] == -2)
    {
        list[0] = inputs().state.exploration.currentScene;
    }
    if (list[1] == -2)
    {
        list[1] = inputs().state.control.currentEvent;
    }
    if (list[11] == -2)
    {
        list[11] = records.sceneEvents(list[0])[list[1]][9];
    }
    if (list[12] == -2)
    {
        list[12] = records.sceneEvents(list[0])[list[1]][10];
    }
    int prePic = records.sceneEvents(list[0])[list[1]][5];
    if (mods::active(inputs()).clearPreviousEventTile(list[0], inputs().state.exploration.currentScene))
    {
        records.sceneTiles(list[0])[3][records.sceneEvents(list[0])[list[1]][10]][records.sceneEvents(list[0])[list[1]][9]] = -1;
    }
    for (int i = 0; i <= 10; i++)
    {
        if (list[2 + i] != -2)
        {
            records.sceneEvents(list[0])[list[1]][i] = list[2 + i];
        }
    }
    records.sceneTiles(list[0])[3][records.sceneEvents(list[0])[list[1]][10]][records.sceneEvents(list[0])[list[1]][9]] = list[1];
    if (list[0] == inputs().state.exploration.currentScene && prePic != records.sceneEvents(list[0])[list[1]][5])
    {
        exploration_->setRefresh(1);
    }
}

int instruct_4(ScriptStateView state, int inum, int jump1, int jump2) { return (inum == state.control.currentItem) ? jump1 : jump2; }

void ScriptMachine::instruct_8(int musicnum) { exploration_->setExitMusic(musicnum); }

void ScriptMachine::instruct_10(int rnum)
{
    for (const auto& item : campaign_->addPartyMember(rnum))
        events_->emplace_back(ItemChangeEvent{item.Number, item.Amount,
            cp950toutf8(inputs().state.campaign.items[item.Number].Name, sizeof(inputs().state.campaign.items[item.Number].Name)), inputs().state.control.location == 2});
}

void ScriptMachine::instruct_12()
{
    for (int i = 0; i < 6; i++)
    {
        int rnum = campaign_->view().teamList[i];
        if (rnum >= 0 && !(campaign_->view().roles[rnum].Hurt > 33 || campaign_->view().roles[rnum].Poison > 0))
        {
            campaign_->setRoleStat(rnum, RoleStat::CurrentHP, campaign_->view().roles[rnum].MaxHP);
            campaign_->setRoleStat(rnum, RoleStat::CurrentMP, campaign_->view().roles[rnum].MaxMP);
            campaign_->setRoleStat(rnum, RoleStat::PhyPower, inputs().content.maxPhysicalPower);
            campaign_->setRoleStat(rnum, RoleStat::Hurt, std::max(0, (int)(campaign_->view().roles[rnum].Hurt - 33)));
            campaign_->setRoleStat(rnum, RoleStat::Poison, std::max(0, (int)(campaign_->view().roles[rnum].Poison - 33)));
        }
    }
}

void ScriptMachine::instruct_13()
{
    exploration_->setRefresh(0);
    events_->emplace_back(ScreenFadeEvent{false});
}

void ScriptMachine::instruct_14()
{
    events_->emplace_back(ScreenFadeEvent{true});
}

void ScriptMachine::instruct_15()
{
    transfer_.location = 4;
    events_->emplace_back(GameOverEvent{});
}

int instruct_16(ScriptStateView state, int rnum, int jump1, int jump2)
{
    return std::find(std::begin(state.campaign.teamList), std::end(state.campaign.teamList), rnum) != std::end(state.campaign.teamList) ? jump1 : jump2;
}

void ScriptMachine::instruct_17(std::vector<int> list)
{
    const ScriptCampaignAccess records((*campaign_));
    auto& state = inputs().state;
    if (list[0] == -2)
    {
        list[0] = state.exploration.currentScene;
    }
    records.sceneTiles(list[0])[list[1]][list[3]][list[2]] = list[4];
    if (list[0] == state.exploration.currentScene)
    {
        exploration_->setRefresh(1);
    }
}

int ScriptMachine::instruct_18(int inum, int jump1, int jump2)
{
    for (int i = 0; i < inputs().content.maxItemAmount; i++)
    {
        if (campaign_->view().inventory[i].Number == inum)
        {
            return jump1;
        }
    }
    return jump2;
}

void ScriptMachine::instruct_19(int x, int y)
{
    exploration_->setScenePosition(y, x);
    exploration_->setCamera(y, x);
    exploration_->setRefresh(0);
    events_->emplace_back(SceneRefreshEvent{});
}

int instruct_20(ScriptStateView state, int jump1, int jump2)
{
    for (int i = 0; i < 6; i++)
    {
        if (state.campaign.teamList[i] < 0)
        {
            return jump2;
        }
    }
    return jump1;
}

void ScriptMachine::instruct_21(int rnum) { campaign_->removePartyMember(rnum); }

void ScriptMachine::instruct_22()
{

    for (int i = 0; i < 6; i++)
    {
        if (campaign_->view().teamList[i] >= 0)
        {
            campaign_->setRoleStat(campaign_->view().teamList[i], RoleStat::CurrentMP, 0);
        }
    }
}

void ScriptMachine::instruct_23(int rnum, int poison)
{
    campaign_->setRoleStat(rnum, RoleStat::UsePoi, poison);
}

void instruct_24() { }

void ScriptMachine::instruct_25(int x1, int y1, int x2, int y2)
{
    events_->emplace_back(SceneAnimationEvent{captureSceneImage(inputs().state), SceneAnimationKind::Camera, y1, x1, y2, x2});
    exploration_->setCamera(y2, x2);
    exploration_->setRefresh(0);
}

void ScriptMachine::instruct_26(int snum, int en, int add1, int add2, int add3)
{
    const ScriptCampaignAccess records((*campaign_));
    if (snum == -2)
    {
        snum = inputs().state.exploration.currentScene;
    }
    records.sceneEvents(snum)[en][2] += add1;
    records.sceneEvents(snum)[en][3] += add2;
    records.sceneEvents(snum)[en][4] += add3;
    if (snum == inputs().state.exploration.currentScene)
    {
        events_->emplace_back(SceneRefreshEvent{});
        exploration_->setRefresh(0);
    }
}

void ScriptMachine::instruct_27(int en, int beginpic, int endpic)
{
    const ScriptCampaignAccess records((*campaign_));
    events_->emplace_back(SceneAnimationEvent{captureSceneImage(inputs().state), SceneAnimationKind::Pictures, 0, 0, 0, 0, {{en, beginpic, endpic, true}}});
    const int finalPicture = std::max(beginpic, endpic + 1);
    if (en == -1) exploration_->setPicture(finalPicture / 2);
    else for (int i = 5; i <= 7; ++i) records.sceneEvents(inputs().state.exploration.currentScene)[en][i] = finalPicture;
}

int instruct_28(ScriptStateView state, int rnum, int e1, int e2, int jump1, int jump2)
{
    return (state.campaign.roles[rnum].Ethics >= e1 && state.campaign.roles[rnum].Ethics <= e2) ? jump1 : jump2;
}

int ScriptMachine::instruct_29(int rnum, int r1, int r2, int jump1, int jump2)
{
    return mods::active(inputs()).attackRequirementMet(campaign_->view().roles[rnum].Attack, r1, r2) ? jump1 : jump2;
}

void ScriptMachine::instruct_30(int x1, int y1, int x2, int y2)
{
    events_->emplace_back(SceneAnimationEvent{captureSceneImage(inputs().state), SceneAnimationKind::Walk, y1, x1, y2, x2});
    if (x2 != x1) exploration_->setFacing(x2 > x1 ? 1 : 2);
    if (y2 != y1) exploration_->setFacing(y2 > y1 ? 3 : 0);
    exploration_->setScenePosition(y2, x2); exploration_->resetStep();
    exploration_->setCamera(y2, x2);
    exploration_->setPicture(2501 + inputs().state.exploration.sceneFacing * 7);
    exploration_->setRefresh(0);
}

int ScriptMachine::instruct_31(int moneynum, int jump1, int jump2)
{
    for (int i = 0; i < inputs().content.maxItemAmount; i++)
    {
        if (campaign_->view().inventory[i].Number == inputs().content.moneyId && campaign_->view().inventory[i].Amount >= moneynum)
        {
            return jump1;
        }
    }
    return jump2;
}

void ScriptMachine::instruct_32(int inum, int amount) { campaign_->changeItemQuantity(inum, amount); }

void ScriptMachine::instruct_33(int rnum, int magicnum, int dismode)
{
    campaign_->learnMagic(rnum, magicnum);
    if (dismode == 0)
        events_->emplace_back(ScriptNoticeEvent{
            cp950toutf8(campaign_->view().roles[rnum].Name, sizeof(campaign_->view().roles[rnum].Name)), "學會",
            cp950toutf8(campaign_->view().magics[magicnum].Name, sizeof(campaign_->view().magics[magicnum].Name)), {}});
}

void ScriptMachine::instruct_34(int rnum, int iq)
{
    iq = std::min(iq, 100 - campaign_->view().roles[rnum].Aptitude);
    campaign_->changeRoleStat(rnum, RoleStat::Aptitude, iq);
    if (iq > 0) events_->emplace_back(ScriptNoticeEvent{
        cp950toutf8(campaign_->view().roles[rnum].Name, sizeof(campaign_->view().roles[rnum].Name)), "資質增加", {}, iq});
}

void ScriptMachine::instruct_35(int rnum, int magiclistnum, int magicnum, int exp)
{

    if (magiclistnum < 0 || magiclistnum > 9)
    {
        for (int i = 0; i < 10; i++)
        {
            if (campaign_->view().roles[rnum].Magic[i] <= 0)
            {
                campaign_->setMagicSlot(rnum, i, magicnum, exp);
                break;
            }
        }
    }
    else
    {
        campaign_->setMagicSlot(rnum, magiclistnum, magicnum, exp);
    }
}

int instruct_36(ScriptStateView state, int sexual, int jump1, int jump2)
{
    if (sexual > 255)
    {
        return (state.scripts.x50[0x7000] == 0) ? jump1 : jump2;
    }
    return (state.campaign.roles[0].Sexual == sexual) ? jump1 : jump2;
}

void ScriptMachine::instruct_37(int ethics)
{

    campaign_->changeRoleStat(0, RoleStat::Ethics, ethics);
    if (campaign_->view().roles[0].Ethics > 100)
    {
        campaign_->setRoleStat(0, RoleStat::Ethics, 100);
    }
    if (campaign_->view().roles[0].Ethics < 0)
    {
        campaign_->setRoleStat(0, RoleStat::Ethics, 0);
    }
}

void ScriptMachine::instruct_38(int snum, int layernum, int oldpic, int newpic)
{
    const ScriptCampaignAccess records((*campaign_));
    if (snum == -2)
    {
        snum = inputs().state.exploration.currentScene;
    }
    for (int i1 = 0; i1 < 64; i1++)
    {
        for (int i2 = 0; i2 < 64; i2++)
        {
            if (records.sceneTiles(snum)[layernum][i1][i2] == oldpic)
            {
                records.sceneTiles(snum)[layernum][i1][i2] = newpic;
            }
        }
    }
    if (snum == inputs().state.exploration.currentScene)
    {
        events_->emplace_back(SceneRefreshEvent{});
        exploration_->setRefresh(0);
    }
}

void ScriptMachine::instruct_39(int snum)
{
    campaign_->setSceneEntryCondition(snum, 0);
}

void ScriptMachine::instruct_40(int director)
{
    exploration_->setFacing(director);
    exploration_->setPicture(2500 + inputs().state.exploration.sceneFacing * 7 + 1);
    events_->emplace_back(SceneRefreshEvent{});
}

void ScriptMachine::instruct_41(int rnum, int inum, int amount) { campaign_->changePersonalItemQuantity(rnum, inum, amount); }

int instruct_42(ScriptStateView state, int jump1, int jump2)
{
    for (int i = 0; i < 6; i++)
    {
        if (state.campaign.teamList[i] >= 0 && state.campaign.roles[state.campaign.teamList[i]].Sexual == 1)
        {
            return jump1;
        }
    }
    return jump2;
}

int ScriptMachine::instruct_43(int inum, int jump1, int jump2) { return instruct_18(inum, jump1, jump2); }

void ScriptMachine::instruct_44(int enum1, int beginpic1, int endpic1, int enum2, int beginpic2, int endpic2)
{
    const ScriptCampaignAccess records((*campaign_));
    if (enum1 == -1)
    {
        enum1 = inputs().state.control.currentEvent;
    }
    if (enum2 == -1)
    {
        enum2 = inputs().state.control.currentEvent;
    }
    records.sceneTiles(inputs().state.exploration.currentScene)[3][records.sceneEvents(inputs().state.exploration.currentScene)[enum1][10]][records.sceneEvents(inputs().state.exploration.currentScene)[enum1][9]] = enum1;
    records.sceneTiles(inputs().state.exploration.currentScene)[3][records.sceneEvents(inputs().state.exploration.currentScene)[enum2][10]][records.sceneEvents(inputs().state.exploration.currentScene)[enum2][9]] = enum2;
    events_->emplace_back(SceneAnimationEvent{captureSceneImage(inputs().state), SceneAnimationKind::Pictures, 0, 0, 0, 0, {{enum1, beginpic1, endpic1 - beginpic1 + beginpic1}, {enum2, beginpic2, endpic1 - beginpic1 + beginpic2}}});
    int count = std::max(0, endpic1 - beginpic1 + 1);
    records.sceneEvents(inputs().state.exploration.currentScene)[enum1][5] = beginpic1 + count;
    records.sceneEvents(inputs().state.exploration.currentScene)[enum2][5] = beginpic2 + count;
}

void ScriptMachine::instruct_44e(int enum1, int beginpic1, int endpic1, int enum2, int beginpic2, int enum3, int beginpic3)
{
    const ScriptCampaignAccess records((*campaign_));
    records.sceneTiles(inputs().state.exploration.currentScene)[3][records.sceneEvents(inputs().state.exploration.currentScene)[enum1][10]][records.sceneEvents(inputs().state.exploration.currentScene)[enum1][9]] = enum1;
    records.sceneTiles(inputs().state.exploration.currentScene)[3][records.sceneEvents(inputs().state.exploration.currentScene)[enum2][10]][records.sceneEvents(inputs().state.exploration.currentScene)[enum2][9]] = enum2;
    records.sceneTiles(inputs().state.exploration.currentScene)[3][records.sceneEvents(inputs().state.exploration.currentScene)[enum3][10]][records.sceneEvents(inputs().state.exploration.currentScene)[enum3][9]] = enum3;
    events_->emplace_back(SceneAnimationEvent{captureSceneImage(inputs().state), SceneAnimationKind::Pictures, 0, 0, 0, 0, {{enum1, beginpic1, endpic1 - beginpic1 + beginpic1}, {enum2, beginpic2, endpic1 - beginpic1 + beginpic2}, {enum3, beginpic3, endpic1 - beginpic1 + beginpic3}}});
    int count = std::max(0, endpic1 - beginpic1 + 1);
    records.sceneEvents(inputs().state.exploration.currentScene)[enum1][5] = beginpic1 + count;
    records.sceneEvents(inputs().state.exploration.currentScene)[enum2][5] = beginpic2 + count;
    records.sceneEvents(inputs().state.exploration.currentScene)[enum3][5] = beginpic3 + count;
}

void ScriptMachine::instruct_45(int rnum, int speed)
{
    campaign_->changeRoleStat(rnum, RoleStat::Speed, speed);
    events_->emplace_back(ScriptNoticeEvent{
        cp950toutf8(campaign_->view().roles[rnum].Name, sizeof(campaign_->view().roles[rnum].Name)), "輕功增加", {}, speed});
}

void ScriptMachine::instruct_46(int rnum, int mp)
{
    campaign_->changeRoleStat(rnum, RoleStat::MaxMP, mp);
    campaign_->setRoleStat(rnum, RoleStat::CurrentMP, campaign_->view().roles[rnum].MaxMP);
    events_->emplace_back(ScriptNoticeEvent{
        cp950toutf8(campaign_->view().roles[rnum].Name, sizeof(campaign_->view().roles[rnum].Name)), "內力增加", {}, mp});
}

void ScriptMachine::instruct_47(int rnum, int attack)
{
    campaign_->changeRoleStat(rnum, RoleStat::Attack, attack);
    events_->emplace_back(ScriptNoticeEvent{
        cp950toutf8(campaign_->view().roles[rnum].Name, sizeof(campaign_->view().roles[rnum].Name)), "武力增加", {}, attack});
}

void ScriptMachine::instruct_48(int rnum, int hp)
{
    campaign_->changeRoleStat(rnum, RoleStat::MaxHP, hp);
    campaign_->setRoleStat(rnum, RoleStat::CurrentHP, campaign_->view().roles[rnum].MaxHP);
    events_->emplace_back(ScriptNoticeEvent{
        cp950toutf8(campaign_->view().roles[rnum].Name, sizeof(campaign_->view().roles[rnum].Name)), "生命增加", {}, hp});
}

void ScriptMachine::instruct_49(int rnum, int mpProportion)
{
    campaign_->setRoleStat(rnum, RoleStat::MPType, mpProportion);
}

int ScriptMachine::instruct_50(std::vector<int> list)
{
    if (mods::active(inputs()).instruction50UsesItemCheck(list[0]))
    {
        int p = 0;
        for (int i = 0; i < 5; i++)
        {
            p += instruct_18(list[i], 1, 0);
        }
        return (p == 5) ? list[5] : list[6];
    }
    return instruct_50e(list[0], list[1], list[2], list[3], list[4], list[5], list[6]);
}

void ScriptMachine::instruct_51() { instruct_1(inputs().content.softstarBeginTalk + random_->next() % inputs().content.softstarNumTalk, 0x72, 0); }

void ScriptMachine::instruct_52()
{
    events_->emplace_back(ScriptNoticeEvent{{}, "你的品德指數為：", {}, campaign_->view().roles[0].Ethics});
}

void ScriptMachine::instruct_53()
{
    events_->emplace_back(ScriptNoticeEvent{{}, "你的聲望指數為：", {}, campaign_->view().roles[0].Repute});
}

void ScriptMachine::instruct_54()
{

    for (int i = 0; i <= 100; i++)
    {
        campaign_->setSceneEntryCondition(i, 0);
    }
    campaign_->setSceneEntryCondition(2, 2);
    campaign_->setSceneEntryCondition(38, 2);
    campaign_->setSceneEntryCondition(75, 1);
    campaign_->setSceneEntryCondition(80, 1);
}

int instruct_55(ScriptStateView state, int en, int Value, int jump1, int jump2)
{
    return (state.campaign.sceneEvents[state.exploration.currentScene][en][2] == Value) ? jump1 : jump2;
}

void ScriptMachine::instruct_56(int repute)
{
    campaign_->changeRoleStat(0, RoleStat::Repute, repute);
    if (campaign_->view().roles[0].Repute > 200 && campaign_->view().roles[0].Repute - repute <= 200)
    {
        std::vector<int> list = { 70, 11, 0, 11, 0x3A4, -1, -1, 0x1F20, 0x1F20, 0x1F20, 0, 18, 21 };
        instruct_3(list);
    }
}

void ScriptMachine::instruct_57()
{
    instruct_27(-1, 3832 * 2, 3844 * 2);
    instruct_44e(2, 3845 * 2, 3873 * 2, 3, 3874 * 2, 4, 3903 * 2);
}

void ScriptMachine::instruct_59()
{

    for (int i = 1; i < 6; i++)
    {
        campaign_->clearPartySlot(i);
    }
}

int instruct_60(ScriptStateView state, int snum, int en, int pic, int jump1, int jump2)
{
    if (snum == -2)
    {
        snum = state.exploration.currentScene;
    }
    if (state.campaign.sceneEvents[snum][en][5] == pic || state.campaign.sceneEvents[snum][en][6] == pic || state.campaign.sceneEvents[snum][en][7] == pic)
    {
        return jump1;
    }
    return jump2;
}

int instruct_61(ScriptStateView state, int jump1, int jump2)
{
    for (int i = 11; i <= 24; i++)
    {
        if (state.campaign.sceneEvents[state.exploration.currentScene][i][5] != 4664)
        {
            return jump2;
        }
    }
    return jump1;
}

void ScriptMachine::instruct_62(int enum1, int beginpic1, int endpic1, int enum2, int beginpic2, int endpic2)
{
    exploration_->setPicture(-1);
    instruct_44(enum1, beginpic1, endpic1, enum2, beginpic2, endpic2);
    transfer_.location = 3;
    endAmi();
}

void ScriptMachine::endAmi()
{
    instruct_14();
    events_->emplace_back(EndingEvent{filefunc::readFileToString(inputs().content.appPath + "list/end.txt")});
}

void ScriptMachine::instruct_63(int rnum, int sexual)
{
    campaign_->setRoleStat(rnum, RoleStat::Sexual, sexual);
}

void ScriptMachine::instruct_66(int musicnum)
{
    events_->emplace_back(MusicEvent{musicnum});
}

void ScriptMachine::instruct_67(int soundNumber)
{
    events_->emplace_back(SoundEvent{soundNumber});
}

int scriptValue(ScriptStateView state, int bit, int t, int x)
{
    return (t & (1 << bit)) ? state.scripts.x50[x] : x;
}

int cutRegion(int x)
{
    if (x >= 0x8000 || x < -0x8000)
    {
        return (x + 0x8000) % 0x10000 - 0x8000;
    }
    return x;
}

int ScriptMachine::instruct_50e(int code, int e1, int e2, int e3, int e4, int e5, int e6)
{
    const ScriptCampaignAccess records((*campaign_));
    ScriptMemoryView memory(*this, *campaign_, *battle_);
    int t1, i, len, i1, i2, x, y, w, h, w1, h1;
    char *p, *p1, *p2;
    std::string str, word, word1;
    switch (code)
    {
    case 0: memory.word(e1) = e2; break;
    case 1:
        t1 = cutRegion(e3 + scriptValue(inputs().state, 0, e1, e4));
        memory.word(t1) = scriptValue(inputs().state, 1, e1, e5);
        if (e2 == 1)
        {
            memory.word(t1) &= 0xFF;
        }
        break;
    case 2:
        t1 = cutRegion(e3 + scriptValue(inputs().state, 0, e1, e4));
        memory.word(e5) = memory.word(t1);
        if (e2 == 1)
        {
            memory.word(t1) &= 0xFF;
        }
        break;
    case 3:
    {
        t1 = scriptValue(inputs().state, 0, e1, e5);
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
        t1 = scriptValue(inputs().state, 0, e1, e4);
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
        t1 = scriptValue(inputs().state, 0, e1, e2);
        len = 0;
        int offset = 0;
        if (t1 == 0)
        {
            offset = 0;
            len = inputs().content.talkOffsets[0];
        }
        else
        {
            offset = inputs().content.talkOffsets[t1 - 1];
            len = inputs().content.talkOffsets[t1] - offset;
        }
        p = memory.bytes(e3);
        for (i = 0; i < len - 1; i++)
        {
            p[i] = inputs().content.talkBytes[offset + i] ^ 0xFF;
        }
        p[len - 1] = 0;
    }
    break;
    case 9:
    {    // Format the string
        e4 = scriptValue(inputs().state, 0, e1, e4);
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
        e3 = scriptValue(inputs().state, 0, e1, e3);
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
        e3 = scriptValue(inputs().state, 0, e1, e3);
        e4 = scriptValue(inputs().state, 1, e1, e4);
        e5 = scriptValue(inputs().state, 2, e1, e5);
        if (e3 >= 0)
        {
            if (auto* field = memory.recordWord(e2, e3, e4)) *field = e5;
        }
    }
    break;
    case 17:
    {
        e3 = scriptValue(inputs().state, 0, e1, e3);
        e4 = scriptValue(inputs().state, 1, e1, e4);
        if (e3 >= 0)
        {
            if (auto* field = memory.recordWord(e2, e3, e4)) memory.word(e5) = *field;
        }
    }
    break;
    case 18:
    {
        e2 = scriptValue(inputs().state, 0, e1, e2);
        e3 = scriptValue(inputs().state, 1, e1, e3);
        records.party()[e2] = e3;
    }
    break;
    case 19:
    {
        e2 = scriptValue(inputs().state, 0, e1, e2);
        memory.word(e3) = records.party()[e2];
    }
    break;
    case 20:
    {
        e2 = scriptValue(inputs().state, 0, e1, e2);
        memory.word(e3) = 0;
        for (i = 0; i < inputs().content.maxItemAmount; i++)
        {
            if (records.inventory()[i].Number == e2)
            {
                memory.word(e3) = records.inventory()[i].Amount;
                break;
            }
        }
    }
    break;
    case 21:
    {
        e2 = scriptValue(inputs().state, 0, e1, e2);
        e3 = scriptValue(inputs().state, 1, e1, e3);
        e4 = scriptValue(inputs().state, 2, e1, e4);
        e5 = scriptValue(inputs().state, 3, e1, e5);
        records.sceneEvents(e2)[e3][e4] = e5;
    }
    break;
    case 22:
    {
        e2 = scriptValue(inputs().state, 0, e1, e2);
        e3 = scriptValue(inputs().state, 1, e1, e3);
        e4 = scriptValue(inputs().state, 2, e1, e4);
        memory.word(e5) = records.sceneEvents(e2)[e3][e4];
    }
    break;
    case 23:
    {
        e2 = scriptValue(inputs().state, 0, e1, e2);
        e3 = scriptValue(inputs().state, 1, e1, e3);
        e4 = scriptValue(inputs().state, 2, e1, e4);
        e5 = scriptValue(inputs().state, 3, e1, e5);
        e6 = scriptValue(inputs().state, 4, e1, e6);
        records.sceneTiles(e2)[e3][e5][e4] = e6;
    }
    break;
    case 24:
    {
        e2 = scriptValue(inputs().state, 0, e1, e2);
        e3 = scriptValue(inputs().state, 1, e1, e3);
        e4 = scriptValue(inputs().state, 2, e1, e4);
        e5 = scriptValue(inputs().state, 3, e1, e5);
        memory.word(e6) = records.sceneTiles(e2)[e3][e5][e4];
    }
    break;
    case 25:
    {    // Write memory by address
        e5 = scriptValue(inputs().state, 0, e1, e5);
        e6 = scriptValue(inputs().state, 1, e1, e6);
        t1 = (uint16_t)e3 + (uint16_t)e4 * 0x10000 + (uint16_t)e6;
        i = (uint16_t)e3 + (uint16_t)e4 * 0x10000;
        switch (t1)
        {
        case scriptAddress::sceneX: exploration_->setScenePosition(e5, inputs().state.exploration.sceneY); break;
        case scriptAddress::sceneY: exploration_->setScenePosition(inputs().state.exploration.sceneX, e5); break;
        }
        switch (i)
        {
        case scriptAddress::inventory:
            if (e6 % 4 <= 1)
            {
                records.inventory()[e6 / 4].Number = e5;
            }
            else
            {
                records.inventory()[e6 / 4].Amount = e5;
            }
            break;
        case scriptAddress::palette:
            events_->emplace_back(PaletteWriteEvent{e6, e5});
            break;
        case scriptAddress::scene:
            exploration_->setScene(e5);
            break;
        }
    }
    break;
    case 26:
    {    // Read memory by address
        e6 = scriptValue(inputs().state, 0, e1, e6);
        t1 = (uint16_t)e3 + (uint16_t)e4 * 0x10000 + (uint16_t)e6;
        i = (uint16_t)e3 + (uint16_t)e4 * 0x10000;
        switch (t1)
        {
        case scriptAddress::scene: memory.word(e5) = inputs().state.exploration.currentScene; break;
        case scriptAddress::sceneX: memory.word(e5) = inputs().state.exploration.sceneX; break;
        case scriptAddress::sceneY: memory.word(e5) = inputs().state.exploration.sceneY; break;
        case scriptAddress::worldX: memory.word(e5) = inputs().state.exploration.worldX; break;
        case scriptAddress::worldY: memory.word(e5) = inputs().state.exploration.worldY; break;
        case scriptAddress::alwaysOne: memory.word(e5) = 1; break;
        case scriptAddress::facing: memory.word(e5) = inputs().state.exploration.sceneFacing; break;
        case scriptAddress::scriptWord: memory.word(e5) = memory.word(28100); break;
        case scriptAddress::aimX: memory.word(e5) = inputs().state.battle.battleAimX; break;
        case scriptAddress::aimY: memory.word(e5) = inputs().state.battle.battleAimY; break;
        case scriptAddress::clock: memory.word(e5) = std::chrono::duration_cast<std::chrono::milliseconds>(std::chrono::steady_clock::now() - clockOrigin_).count() / 55 % 65536; break;
        }
        if (t1 - scriptAddress::inventory >= 0 && t1 - scriptAddress::inventory < 800)
        {
            i = t1 - scriptAddress::inventory;
            if (i % 4 <= 1)
            {
                memory.word(e5) = records.inventory()[i / 4].Number;
            }
            else
            {
                memory.word(e5) = records.inventory()[i / 4].Amount;
            }
        }
        if (t1 >= scriptAddress::battleField && t1 < scriptAddress::battleFieldEnd)
        {
            i = (t1 - scriptAddress::battleField) / 2;
            memory.word(e5) = inputs().state.battle.battleField[2][i % 64][i / 64];
        }
    }
    break;
    case 27:
    {    // Read name to string
        e3 = scriptValue(inputs().state, 0, e1, e3);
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
        e2 = scriptValue(inputs().state, 0, e1, e2);
        e3 = scriptValue(inputs().state, 1, e1, e3);
        memory.word(e4) = inputs().state.battle.battleField[2][inputs().state.battle.battleAimX][inputs().state.battle.battleAimY];
    }
    break;
    case 30:
    {    // Read battle properties
        e2 = scriptValue(inputs().state, 0, e1, e2);
        e3 = scriptValue(inputs().state, 1, e1, e3);
        memory.word(e4) = memory.battleWord(e2, e3);
    }
    break;
    case 31:
    {    // Write battle properties
        e2 = scriptValue(inputs().state, 0, e1, e2);
        e3 = scriptValue(inputs().state, 1, e1, e3);
        e4 = scriptValue(inputs().state, 2, e1, e4);
        memory.battleWord(e2, e3) = e4;
    }
    break;
    case 32:
    {
        e3 = scriptValue(inputs().state, 0, e1, e3);
        return 655360 * (e3 + 1) + memory.word(e2);
    }
    case 33:
    {    // Draw a string
        e3 = scriptValue(inputs().state, 0, e1, e3);
        e4 = scriptValue(inputs().state, 1, e1, e4);
        e5 = scriptValue(inputs().state, 2, e1, e5);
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
                events_->emplace_back(ScriptTextEvent{cp950toutf8(p1), e3 - 2, e4 + 22 * i - 3, e5 & 0xFF, (e5 & 0xFF00) << 8});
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
        events_->emplace_back(ScriptTextEvent{cp950toutf8(p1), e3 - 2, e4 + 22 * i - 3, e5 & 0xFF, (e5 & 0xFF00) << 8});
        w1 = (int)strlen(p1) * 11;
        if (w1 > w)
        {
            w = w1;
        }
    }
    break;
    case 34:
    {
        e2 = scriptValue(inputs().state, 0, e1, e2);
        e3 = scriptValue(inputs().state, 1, e1, e3);
        e4 = scriptValue(inputs().state, 2, e1, e4);
        e5 = scriptValue(inputs().state, 3, e1, e5);
        events_->emplace_back(ScriptRectangleEvent{e2, e3, e4, e5});
        //UpdateScreen(screen, e2, e3, e4 + 1, e5 + 1);
    }
    break;
    case 37:
    {
        e2 = scriptValue(inputs().state, 0, e1, e2);
        events_->emplace_back(DelayEvent{e2});
    }
    break;
    case 38:
    {
        e2 = scriptValue(inputs().state, 0, e1, e2);
        memory.word(e3) = random_->next() % e2;
    }
    break;
    case 41:
    {    // Draw a picture
        e3 = scriptValue(inputs().state, 0, e1, e3);
        e4 = scriptValue(inputs().state, 1, e1, e4);
        e5 = scriptValue(inputs().state, 2, e1, e5);
        events_->emplace_back(ScriptPictureEvent{e2, e5, e3, e4,
            mods::active(inputs()).eventUsesWorldPictures(inputs().state.control.location, inputs().state.control.currentEvent)});
    }
    break;
    case 42:
    {    // Change position on world map
        e2 = scriptValue(inputs().state, 0, e1, e2);
        e3 = scriptValue(inputs().state, 0, e1, e3);
        exploration_->setWorldPosition(e3, e2);
    }
    break;
    case 43:
    {    // Call another event
        e2 = scriptValue(inputs().state, 0, e1, e2);
        e3 = scriptValue(inputs().state, 1, e1, e3);
        e4 = scriptValue(inputs().state, 2, e1, e4);
        e5 = scriptValue(inputs().state, 3, e1, e5);
        e6 = scriptValue(inputs().state, 4, e1, e6);
        memory.word(0x7100) = e3;
        memory.word(0x7101) = e4;
        memory.word(0x7102) = e5;
        memory.word(0x7103) = e6;
        if (e2 == 202)
        {
            if (e5 == 0)
            {
                instruct_2(e3, e4);
            }
            else
            {
                instruct_32(e3, e4);
            }
        }
        else if (e2 == 201)
        {
            newTalk(e3, e4, e5, e6 % 100, (e6 % 100) / 10, e6 / 100, 0);
        }
        else
        {
            transfer_.invocation = ScriptInvocation{e2};
        }
    }
    break;
    case 44:
    {    // Play animation
        e2 = scriptValue(inputs().state, 0, e1, e2);
        e3 = scriptValue(inputs().state, 1, e1, e3);
        e4 = scriptValue(inputs().state, 2, e1, e4);
        battle_->prepareBattleActionAnimation(e2, e3);
        battle_->emitBattleEffect(e2, e4);
    }
    break;
    case 45:
    {    // Show values
        e2 = scriptValue(inputs().state, 0, e1, e2);
        battle_->emitBattleNumbers(e2);
    }
    break;
    case 46:
    {    // Set effect layer
        e2 = scriptValue(inputs().state, 0, e1, e2);
        e3 = scriptValue(inputs().state, 1, e1, e3);
        e4 = scriptValue(inputs().state, 2, e1, e4);
        e5 = scriptValue(inputs().state, 3, e1, e5);
        e6 = scriptValue(inputs().state, 4, e1, e6);
        ScriptBattleAccess((*battle_)).markRectangle(e2, e3, e2 + e4 - 1, e3 + e5 - 1, e6);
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
        events_->emplace_back(DialogueEvent{std::move(str)});
    }
    break;
    case 49: break;    // In PE files, you can't call any procedure as your wish
    case 52:
    {    // Judge someone grasp some magic
        e2 = scriptValue(inputs().state, 0, e1, e2);
        e3 = scriptValue(inputs().state, 1, e1, e3);
        e4 = scriptValue(inputs().state, 2, e1, e4);
        memory.word(0x7000) = 1;
        if (haveMagic(inputs().state, e2, e3, e4))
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

bool haveMagic(ScriptStateView state, int person, int mnum, int lv)
{
    for (int i = 0; i < 10; i++)
    {
        if (state.campaign.roles[person].Magic[i] == mnum && state.campaign.roles[person].MagLevel[i] >= lv)
        {
            return true;
        }
    }
    return false;
}

void ScriptMachine::studyMagic(int rnum, int magicnum, int newmagicnum, int level, int dismode)
{
    instruct_33(rnum, newmagicnum, dismode);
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

void ScriptMachine::newTalk(int headnum, int talknum, int namenum, int place, int showhead, int color, int frame, const std::string& content, const std::string& disname)
{
    std::string text = content;
    if (text.empty())
    {
        if (talknum >= 0) text = readTalk(inputs(), talknum);
        else if (talknum >= -32767) text = reinterpret_cast<const char*>(&inputs().state.scripts.x50[-talknum]);
    }
    std::string name = disname;
    if (name.empty())
    {
        if (namenum > 0) name = readTalk(inputs(), namenum);
        if (namenum == -2)
        {
            const int portrait = headnum >= 412 && headnum <= 429 ? 0 : headnum;
            for (int role = 0; role < inputs().state.campaign.roleCount; ++role)
                if (campaign_->view().roles[role].HeadNum == portrait || (role == 0 && portrait == 0))
                {
                    name = cp950toutf8(campaign_->view().roles[role].Name, sizeof(campaign_->view().roles[role].Name));
                    break;
                }
        }
    }
    text = replaceStr(text, "&&", cp950toutf8(campaign_->view().roles[0].Name, sizeof(campaign_->view().roles[0].Name)));
    text = replaceStr(replaceStr(text, "$$", ""), "%%", "");
    events_->emplace_back(ExtendedDialogueEvent{std::move(text), std::move(name), headnum, place, showhead, color, frame});
}

void setAttribute(int rnum, int selecttype, int modlevel, int minlevel, int maxlevel)
{
    // 留空 - 原始Pascal中也注释了实现
}

} // namespace kysppc
