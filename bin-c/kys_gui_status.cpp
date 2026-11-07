#include "kys_battle_gui.h"
#include "kys_queries.h"
#include "kys_gui_context.h"
#include "kys_content_io.h"
#include "kys_frontend.h"
#include "kys_presenter.h"

#include "INIReader.h"
#include "filefunc.h"
#include "kys_draw.h"
#include "kys_engine_draw.h"
#include "kys_engine_text.h"
#include "kys_gui_platform.h"
#include "kys_gui_utils.h"
#include "kys_gui_startup.h"
#include "kys_gui_menu.h"
#include "kys_gui_status.h"
#include "kys_rules.h"
#include "mods/mod.h"
#include "rules/growth_state.h"

#include <SDL3/SDL.h>
#include <SDL3_mixer/SDL_mixer.h>
#include <SDL3_ttf/SDL_ttf.h>
#ifdef __EMSCRIPTEN__
#include "kys_web.h"
#include <emscripten.h>
#endif

#include <algorithm>
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <ctime>
#include <format>
#include <array>
#include <fstream>
#include <filesystem>
#include <memory>
#include <random>
#include <stdexcept>
#include <string>
#include <vector>

#ifdef _WIN32
#define NOMINMAX
#include <windows.h>
#endif

namespace kysppc
{

void menuStatus(GuiContext& game)
{
    game.render.redraw();
    game.render.recordFreshScreen(0, 0, game.render.screenWidth(), game.render.screenHeight());
    game.render.updateScreen(game.gui->surfaces().screen, 0, 0, game.render.screenWidth(), game.render.screenHeight());

    if (game.view.state.location == 2)
    {
        const GuiBattleAim request{0, game.view.state.battleCursorX, game.view.state.battleCursorY, 32, 0, 0,
            buildBattleSelection(game.view.state, 0, BattleSelectionMode::Occupied, 32)};
        const auto aim = selectGuiBattleAim(game, request);
        if (aim.accepted)
        {
            const int actor = game.view.state.battleField[2][aim.x][aim.y];
            if (actor >= 0 && actor < game.view.state.battleRoleCount)
            {
                showStatus(game, game.view.state.battleRoles[actor].rnum);
                game.render.updateAllScreen();
                waitAnyKey(game);
            }
        }
    }
    else
    {
        std::string str = "查看隊員狀態";
        game.render.drawTextWithRect(str, 10, 30, 132, game.render.colColor(0x21), game.render.colColor(0x23));
        std::string menuStr[6];
        int amount = 0;
        for (int i = 0; i < 6; i++)
        {
            if (game.view.state.teamList[i] >= 0)
            {
                menuStr[i] = cp950toutf8(game.view.state.roles[game.view.state.teamList[i]].Name, sizeof(game.view.state.roles[game.view.state.teamList[i]].Name));
                amount++;
            }
        }
        commonMenu(game, 10, 65, 85, std::span{menuStr}.first(static_cast<size_t>(amount)), 0, showStatusByTeam);
    }
    game.render.redraw();
    game.render.updateScreen(game.gui->surfaces().screen, 0, 0, game.render.screenWidth(), game.render.screenHeight());
}

void showStatusByTeam(GuiContext& game, int tnum)
{
    if (tnum < 0 || tnum >= 6)
    {
        return;
    }
    if (game.view.state.teamList[tnum] >= 0)
    {
        showStatus(game, game.view.state.teamList[tnum]);
    }
}

void showStatus(GuiContext& game, int rnum)
{
    showStatus(game, rnum, 97, 65);
}

void showStatus(GuiContext& game, int rnum, int x, int y)
{
    showStatus(game, rnum, game.view.state.roles[rnum], x, y);
}

void showStatus(GuiContext& game, int rnum, const TRole& role, int x, int y)
{

    std::string strs[22];
    strs[0] = "等級";
    strs[1] = "生命";
    strs[2] = "內力";
    strs[3] = "體力";
    strs[4] = "經驗";
    strs[5] = "升級";
    strs[6] = "攻擊";
    strs[7] = "防禦";
    strs[8] = "輕功";
    strs[9] = "醫療能力";
    strs[10] = "用毒能力";
    strs[11] = "解毒能力";
    strs[12] = "拳掌功夫";
    strs[13] = "御劍能力";
    strs[14] = "耍刀技巧";
    strs[15] = "特殊兵器";
    strs[16] = "暗器技巧";
    strs[17] = "裝備物品";
    strs[18] = "修煉物品";
    strs[19] = "所會武功";
    strs[20] = "受傷";
    strs[21] = "中毒";

    mods::active(game.view).customizeStatusLabels(strs);

    if (game.view.state.location <= 2)
    {
        game.render.loadFreshScreen(0, 0, game.render.screenWidth(), game.render.screenHeight());
    }

    game.render.drawRectangle(game.gui->surfaces().screen, x, y, 545, 315, 0, game.render.colColor(255), 50);

    game.render.drawHeadPic(role.HeadNum, x + 60, y + 80);
    std::string recordName = cp950toutf8(role.Name, sizeof(role.Name));
    game.render.drawShadowText(recordName, x + 88 - drawLength(recordName) * 5, y + 85, game.render.colColor(0x66), game.render.colColor(0x63));

    for (int i = 0; i <= 5; i++)
    {
        game.render.drawShadowText(strs[i], x + 10, y + 110 + 21 * i, game.render.colColor(0x21), game.render.colColor(0x23));
    }
    for (int i = 6; i <= 16; i++)
    {
        game.render.drawShadowText(strs[i], x + 170, y + 5 + 21 * (i - 6), game.render.colColor(0x64), game.render.colColor(0x66));
    }
    game.render.drawShadowText(strs[19], x + 335, y + 5, game.render.colColor(0x21), game.render.colColor(0x23));

    int addatk = 0, adddef = 0, addspeed = 0;
    if (role.Equip[0] >= 0)
    {
        addatk += game.view.state.items[role.Equip[0]].AddAttack;
        adddef += game.view.state.items[role.Equip[0]].AddDefence;
        addspeed += game.view.state.items[role.Equip[0]].AddSpeed;
    }
    if (role.Equip[1] >= 0)
    {
        addatk += game.view.state.items[role.Equip[1]].AddAttack;
        adddef += game.view.state.items[role.Equip[1]].AddDefence;
        addspeed += game.view.state.items[role.Equip[1]].AddSpeed;
    }

    std::string buf;
    // 右列属性值
    buf = std::format("{:4d}", role.Attack + addatk);
    game.render.drawEngShadowText(buf, x + 260, y + 5 + 21 * 0, game.render.colColor(0x5), game.render.colColor(0x7));
    buf = std::format("{:4d}", role.Defence + adddef);
    game.render.drawEngShadowText(buf, x + 260, y + 5 + 21 * 1, game.render.colColor(0x5), game.render.colColor(0x7));
    buf = std::format("{:4d}", role.Speed + addspeed);
    game.render.drawEngShadowText(buf, x + 260, y + 5 + 21 * 2, game.render.colColor(0x5), game.render.colColor(0x7));
    // 医疗~暗器
    int16_t TRole::*pdata[] = { &TRole::Attack, &TRole::Defence, &TRole::Speed, &TRole::Medicine, &TRole::UsePoi, &TRole::MedPoi, &TRole::Fist, &TRole::Sword, &TRole::Knife, &TRole::Unusual, &TRole::HidWeapon };
    for (int i = 0; i < 11; i++)
    {
        if (i < 3)
        {
            continue;    // 攻防轻功已画
        }
        buf = std::format("{:4d}", role.*pdata[i]);
        game.render.drawEngShadowText(buf, x + 260, y + 5 + 21 * i, game.render.colColor(0x5), game.render.colColor(0x7));
    }

    // 左列属性值
    buf = std::format("{:4d}", role.Level);
    game.render.drawEngShadowText(buf, x + 90, y + 110, game.render.colColor(0x5), game.render.colColor(0x7));

    // 生命 - 受伤程度影响CurrentHP颜色
    uint32_t color1, color2;
    if (role.Hurt >= 67)
    {
        color1 = game.render.colColor(0x14);
        color2 = game.render.colColor(0x16);
    }
    else if (role.Hurt >= 34)
    {
        color1 = game.render.colColor(0xE);
        color2 = game.render.colColor(0x10);
    }
    else
    {
        color1 = game.render.colColor(0x7);
        color2 = game.render.colColor(0x5);
    }
    buf = std::format("{:4d}", role.CurrentHP);
    game.render.drawEngShadowText(buf, x + 60, y + 131, color1, color2);
    game.render.drawEngShadowText("/", x + 100, y + 131, game.render.colColor(0x64), game.render.colColor(0x66));
    // MaxHP - 中毒程度影响颜色
    if (role.Poison >= 67)
    {
        color1 = game.render.colColor(0x35);
        color2 = game.render.colColor(0x37);
    }
    else if (role.Poison >= 34)
    {
        color1 = game.render.colColor(0x30);
        color2 = game.render.colColor(0x32);
    }
    else
    {
        color1 = game.render.colColor(0x21);
        color2 = game.render.colColor(0x23);
    }
    buf = std::format("{:4d}", role.MaxHP);
    game.render.drawEngShadowText(buf, x + 110, y + 131, color1, color2);

    // 内力 - 依据内力性质使用颜色
    if (role.MPType == 0)
    {
        color1 = game.render.colColor(0x50);
        color2 = game.render.colColor(0x4E);
    }
    else if (role.MPType == 1)
    {
        color1 = game.render.colColor(0x5);
        color2 = game.render.colColor(0x7);
    }
    else
    {
        color1 = game.render.colColor(0x64);
        color2 = game.render.colColor(0x66);
    }
    buf = std::format("{:4d}/{:4d}", role.CurrentMP, role.MaxMP);
    game.render.drawEngShadowText(buf, x + 60, y + 152, color1, color2);

    // 体力/上限
    buf = std::format("{:4d}/{:4d}", role.PhyPower, game.view.content.maxPhysicalPower);
    game.render.drawEngShadowText(buf, x + 60, y + 173, game.render.colColor(0x5), game.render.colColor(0x7));

    // 经验
    buf = std::format("{:5d}", (uint16_t)role.Exp);
    game.render.drawEngShadowText(buf, x + 100, y + 194, game.render.colColor(0x5), game.render.colColor(0x7));
    // 升级所需经验
    if (nextLevelExperience(game.view, role) >= 0)
    {
        buf = std::format("{:5d}", nextLevelExperience(game.view, role));
    }
    else
    {
        buf = "    -";
    }
    game.render.drawEngShadowText(buf, x + 100, y + 215, game.render.colColor(0x5), game.render.colColor(0x7));

    // 武功列表
    for (int i = 0; i < 10; i++)
    {
        if (role.Magic[i] > 0 && role.Magic[i] < 999)
        {
            int mnum = role.Magic[i];
            int levelIdx = role.MagLevel[i] / 100;    // 0-based index
            std::string mname = cp950toutf8(game.view.state.magics[mnum].Name, sizeof(game.view.state.magics[mnum].Name));
            game.render.drawShadowText(mname, x + 335, y + 26 + 21 * i, game.render.colColor(0x5), game.render.colColor(0x7));
            buf = std::format("{:2d}", levelIdx + 1);
            game.render.drawEngShadowText(buf, x + 462, y + 26 + 21 * i, game.render.colColor(0x64), game.render.colColor(0x66));
            int curPower = game.view.state.magics[mnum].Attack[levelIdx];
            buf = std::format("{:4d}", curPower);
            game.render.drawEngShadowText(buf, x + 482, y + 26 + 21 * i, game.render.colColor(0x5), game.render.colColor(0x7));
            int areaType = game.view.state.magics[mnum].AttAreaType;
            const char* areaStr = (areaType == 0) ? "點" : (areaType == 1) ? "線" :
                (areaType == 2)                                            ? "十" :
                (areaType == 3)                                            ? "面" :
                                                                             "?";
            game.render.drawShadowText(areaStr, x + 522, y + 26 + 21 * i, game.render.colColor(0x50), game.render.colColor(0x4E));
        }
    }

    // 装备物品 / 修炼物品
    game.render.drawShadowText(strs[17], x + 170, y + 240, game.render.colColor(0x21), game.render.colColor(0x23));
    game.render.drawShadowText(strs[18], x + 335, y + 240, game.render.colColor(0x21), game.render.colColor(0x23));
    if (role.Equip[0] >= 0)
    {
        game.render.drawBig5ShadowText(game.view.state.items[role.Equip[0]].Name, x + 180, y + 261, game.render.colColor(0x5), game.render.colColor(0x7));
    }
    if (role.Equip[1] >= 0)
    {
        game.render.drawBig5ShadowText(game.view.state.items[role.Equip[1]].Name, x + 180, y + 282, game.render.colColor(0x5), game.render.colColor(0x7));
    }

    // 修炼秘笈
    if (role.PracticeBook >= 0)
    {
        int mlevel = 1;
        int magicnum = game.view.state.items[role.PracticeBook].Magic;
        if (magicnum > 0)
        {
            for (int i = 0; i < 10; i++)
            {
                if (role.Magic[i] == magicnum)
                {
                    mlevel = role.MagLevel[i] / 100 + 1;
                    break;
                }
            }
        }
        int needexp = mlevel * game.view.state.items[role.PracticeBook].NeedExp * (7 - role.Aptitude / 15);
        game.render.drawBig5ShadowText(game.view.state.items[role.PracticeBook].Name, x + 345, y + 261, game.render.colColor(0x5), game.render.colColor(0x7));
        if (mlevel == 10)
        {
            buf = std::format("{:5d}/=", (uint16_t)role.ExpForBook);
        }
        else
        {
            buf = std::format("{:5d}/{:5d}", (uint16_t)role.ExpForBook, needexp);
        }
        game.render.drawEngShadowText(buf, x + 352, y + 282, game.render.colColor(0x64), game.render.colColor(0x66));
    }

    // 隐藏属性右侧小框
    {
        int hx = x + 550;
        int hy = y;
        game.render.drawRectangle(game.gui->surfaces().screen, hx, hy, 140, 292, 0, game.render.colColor(255), 50);
        game.render.drawShadowText("隱藏屬性", hx + 5, hy + 5, game.render.colColor(0x21), game.render.colColor(0x23));

        struct
        {
            const char* label;
            int val;
            uint32_t c1;
            uint32_t c2;
        } hiddenAttrs[] = {
            { "序號", rnum, game.render.colColor(0x64), game.render.colColor(0x66) },
            { "受傷", role.Hurt, game.render.colColor(0x10), game.render.colColor(0x13) },
            { "中毒", role.Poison, game.render.colColor(0x35), game.render.colColor(0x37) },
            { "抗毒", role.DefPoi, game.render.colColor(0x5), game.render.colColor(0x7) },
            { "攻擊帶毒", role.AttPoi, game.render.colColor(0x35), game.render.colColor(0x37) },
            { "資質", role.Aptitude, game.render.colColor(0x64), game.render.colColor(0x66) },
            { "學識", role.Knowledge, game.render.colColor(0x64), game.render.colColor(0x66) },
            { "體質", role.IncLife, game.render.colColor(0x64), game.render.colColor(0x66) },
            { "左右互博", role.AttTwice, game.render.colColor(0x64), game.render.colColor(0x66) },
            { "道德", role.Ethics, game.render.colColor(0x21), game.render.colColor(0x23) },
            { "聲望", role.Repute, game.render.colColor(0x21), game.render.colColor(0x23) },
        };

        constexpr int hiddenAttrCount = sizeof(hiddenAttrs) / sizeof(hiddenAttrs[0]);
        for (int i = 0; i < hiddenAttrCount; i++)
        {
            game.render.drawShadowText(hiddenAttrs[i].label, hx + 5, hy + 30 + 21 * i, game.render.colColor(0x64), game.render.colColor(0x66));
            buf = std::format("{:4d}", hiddenAttrs[i].val);
            game.render.drawEngShadowText(buf, hx + 80, hy + 30 + 21 * i, hiddenAttrs[i].c1, hiddenAttrs[i].c2);
        }

        const char* sexText = "男";
        if (role.Sexual == 1)
        {
            sexText = "女";
        }
        else if (role.Sexual == 2)
        {
            sexText = "太監";
        }
        int sexRow = hiddenAttrCount;
        game.render.drawShadowText("性別", hx + 5, hy + 30 + 21 * sexRow, game.render.colColor(0x64), game.render.colColor(0x66));
        buf = sexText;
        game.render.drawShadowText(buf, hx + 120 - drawLength(buf) * 10, hy + 30 + 21 * sexRow, game.render.colColor(0x64), game.render.colColor(0x66));
    }

    game.render.updateScreen(game.gui->surfaces().screen, x, y, 695, 316);
}

void showSimpleStatus(GuiContext& game, int rnum, int x, int y)
{
    showSimpleStatus(game, game.view.state.roles[rnum], x, y);
}

void showSimpleStatus(GuiContext& game, const TRole& role, int x, int y)
{

    // 匹配Pascal版简易状态显示
    std::string strs[4] = { "等級", "生命", "內力", "體力" };

    game.render.drawRectangle(game.gui->surfaces().screen, x, y, 145, 173, 0, game.render.colColor(255), 50);
    game.render.drawHeadPic(role.HeadNum, x + 50, y + 63);
    std::string recordName = cp950toutf8(role.Name, sizeof(role.Name));
    game.render.drawShadowText(recordName, x + 80 - drawLength(recordName) * 5, y + 65, game.render.colColor(0x64), game.render.colColor(0x66));
    for (int i = 0; i <= 3; i++)
    {
        game.render.drawShadowText(strs[i], x + 3, y + 86 + 21 * i, game.render.colColor(0x21), game.render.colColor(0x23));
    }

    std::string buf;
    buf = std::format("{:9d}", role.Level);
    game.render.drawEngShadowText(buf, x + 50, y + 86, game.render.colColor(0x5), game.render.colColor(0x7));

    // HP颜色: 轻伤黄, 重伤红, 正常白
    uint32_t c1, c2;
    if (role.Hurt >= 67)
    {
        c1 = game.render.colColor(0x14);
        c2 = game.render.colColor(0x16);
    }
    else if (role.Hurt >= 34)
    {
        c1 = game.render.colColor(0xE);
        c2 = game.render.colColor(0x10);
    }
    else
    {
        c1 = game.render.colColor(0x5);
        c2 = game.render.colColor(0x7);
    }
    buf = std::format("{:4d}", role.CurrentHP);
    game.render.drawEngShadowText(buf, x + 50, y + 107, c1, c2);
    game.render.drawEngShadowText("/", x + 90, y + 107, game.render.colColor(0x64), game.render.colColor(0x66));
    // MaxHP颜色: 中毒绿, 重毒暗绿, 正常暗
    if (role.Poison >= 67)
    {
        c1 = game.render.colColor(0x35);
        c2 = game.render.colColor(0x37);
    }
    else if (role.Poison >= 34)
    {
        c1 = game.render.colColor(0x30);
        c2 = game.render.colColor(0x32);
    }
    else
    {
        c1 = game.render.colColor(0x21);
        c2 = game.render.colColor(0x23);
    }
    buf = std::format("{:4d}", role.MaxHP);
    game.render.drawEngShadowText(buf, x + 100, y + 107, c1, c2);

    // MP颜色: 内力属性
    if (role.MPType == 0)
    {
        c1 = game.render.colColor(0x50);
        c2 = game.render.colColor(0x4E);
    }
    else if (role.MPType == 1)
    {
        c1 = game.render.colColor(0x5);
        c2 = game.render.colColor(0x7);
    }
    else
    {
        c1 = game.render.colColor(0x64);
        c2 = game.render.colColor(0x66);
    }
    buf = std::format("{:4d}/{:4d}", role.CurrentMP, role.MaxMP);
    game.render.drawEngShadowText(buf, x + 50, y + 128, c1, c2);

    buf = std::format("{:9d}", role.PhyPower);
    game.render.drawEngShadowText(buf, x + 50, y + 149, game.render.colColor(0x5), game.render.colColor(0x7));
}


} // namespace kysppc
