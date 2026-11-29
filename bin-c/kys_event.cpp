#include "kys_event.h"
#include "kys_content.h"
#include "kys_script_memory.h"
#include "kys_text.h"
#include "kys_view.h"
#include "PotConv.h"
#include "filefunc.h"

#include <algorithm>
#include <cstring>

namespace kysppc
{

// ---- 基本事件指令 ----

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

int instruct_4(ScriptStateView state, int inum, int jump1, int jump2) { return (inum == state.control.currentItem) ? jump1 : jump2; }

int instruct_16(ScriptStateView state, int rnum, int jump1, int jump2)
{
    return std::find(std::begin(state.campaign.teamList), std::end(state.campaign.teamList), rnum) != std::end(state.campaign.teamList) ? jump1 : jump2;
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

void instruct_24() { }

int instruct_28(ScriptStateView state, int rnum, int e1, int e2, int jump1, int jump2)
{
    return (state.campaign.roles[rnum].Ethics >= e1 && state.campaign.roles[rnum].Ethics <= e2) ? jump1 : jump2;
}

int instruct_36(ScriptStateView state, int sexual, int jump1, int jump2)
{
    if (sexual > 255)
    {
        return (state.scripts.x50[0x7000] == 0) ? jump1 : jump2;
    }
    return (state.campaign.roles[0].Sexual == sexual) ? jump1 : jump2;
}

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

int instruct_55(ScriptStateView state, int en, int Value, int jump1, int jump2)
{
    return (state.campaign.sceneEvents[state.exploration.currentScene][en][2] == Value) ? jump1 : jump2;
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

void setAttribute(int rnum, int selecttype, int modlevel, int minlevel, int maxlevel)
{
    // 留空 - 原始Pascal中也注释了实现
}

} // namespace kysppc
