#include "kys_runtime.h"
#include "kys_script_gui.h"
#include "kys_event.h"
#include "kys_frontend.h"
#include "kys_draw.h"
#include "kys_engine.h"
#include "kys_main.h"
#include <algorithm>
#include <format>
#include <cstring>

void PlaySceneAnimation(GameRuntime& game, const SceneAnimationEvent& animation)
{
    if (!animation.scene || !screen) return;
    auto image = *animation.scene;
    InitialScene(game, image, 0);
    auto draw = [&](int milliseconds) {
        CheckBasicEvent(game);
        DrawScene(game, image);
        UpdateScreen(game, screen, 0, 0, ScreenWidth(), ScreenHeight());
        SDL_Delay(milliseconds);
    };
    if (animation.kind == SceneAnimationKind::Pictures)
    {
        if (animation.sprites.empty()) return;
        const auto& first = animation.sprites.front();
        const int count = std::max(0, first.end - first.begin + 1);
        for (int frame = 0; frame <= count; ++frame)
        {
            for (const auto& sprite : animation.sprites)
            {
                if (sprite.event < 0) image.picture = (sprite.begin + frame) / 2;
                else if (sprite.event < 200)
                    for (int field = 5; field <= (sprite.fullRange ? 7 : 5); ++field)
                        image.objects[sprite.event][field] = sprite.begin + frame;
            }
            InitialScene(game, image, 1);
            draw(20);
        }
        return;
    }
    int x = animation.fromX, y = animation.fromY;
    auto move = [&](int nextX, int nextY) {
        if (animation.kind == SceneAnimationKind::Walk)
        {
            image.face = nextX != x ? (nextX > x ? 3 : 0) : (nextY > y ? 1 : 2);
            image.x = nextX; image.y = nextY;
            image.step = image.step % 6 + 1;
            image.picture = game.content.BEGIN_WALKPIC + image.face * 7 + image.step;
        }
        image.cameraX = nextX; image.cameraY = nextY;
        x = nextX; y = nextY;
        draw(50);
    };
    while (y != animation.toY) move(x, y + (y < animation.toY ? 1 : -1));
    while (x != animation.toX) move(x + (x < animation.toX ? 1 : -1), y);
    if (animation.kind == SceneAnimationKind::Walk)
    {
        image.step = 0;
        image.picture = 2501 + image.face * 7;
        draw(0);
    }
}

void PlayScriptNotice(GameRuntime& game, const ScriptNoticeEvent& notice)
{
    const bool hasName = !notice.name.empty();
    const int width = hasName ? 145 : 220;
    const int x = CENTER_X - width / 2;
    DrawRectangle(game, screen, x, 98, width, notice.detail.empty() ? (hasName ? 51 : 26) : 76, 0, ColColor(game, 255), 50);
    if (hasName) DrawShadowText(game, notice.name, x + 5, 100, ColColor(game, 0x21), ColColor(game, 0x23));
    DrawShadowText(game, notice.label, x + 5, hasName ? 125 : 100, ColColor(game, 5), ColColor(game, 7));
    if (notice.amount) DrawEngShadowText(game, std::format("{:4d}", *notice.amount), x + width - 50, hasName ? 125 : 100, ColColor(game, 0x64), ColColor(game, 0x66));
    if (!notice.detail.empty()) DrawShadowText(game, notice.detail, x + 5, 150, ColColor(game, 0x64), ColColor(game, 0x66));
    UpdateAllScreen(game);
    WaitAnyKey(game);
    Redraw(game);
}

static int WaitDialogueAdvance(GameRuntime& game)
{
    static uint64_t nextRepeat = 0;
    static bool repeated = false;
    constexpr uint64_t initialDelay = 650;
    constexpr uint64_t repeatInterval = 350;

    while (true)
    {
        while (SDL_PollEvent(&event))
        {
            CheckBasicEvent(game);
            if (event.type == SDL_EVENT_WINDOW_FOCUS_LOST)
            {
                nextRepeat = 0;
                repeated = false;
            }
            if (event.type == SDL_EVENT_KEY_UP || event.type == SDL_EVENT_MOUSE_BUTTON_UP)
            {
                const bool confirm = (event.type == SDL_EVENT_KEY_UP &&
                    (event.key.key == SDLK_RETURN || event.key.key == SDLK_KP_ENTER || event.key.key == SDLK_SPACE)) ||
                    (event.type == SDL_EVENT_MOUSE_BUTTON_UP && event.button.button == SDL_BUTTON_LEFT);
                int key = event.key.key;
                if (event.type == SDL_EVENT_MOUSE_BUTTON_UP)
                {
                    key = 0;
                    if (event.button.button == SDL_BUTTON_LEFT)
                    {
                        key = SDLK_SPACE;
                        if (CellPhone == 1)
                        {
                            int x, y;
                            SDL_GetMouseState2(x, y);
                            if (x > CENTER_X * 2 - 100 && y < 100)
                                key = SDLK_Y;
                        }
                    }
                    else if (event.button.button == SDL_BUTTON_RIGHT)
                        key = SDLK_ESCAPE;
                }
                if (confirm && repeated)
                {
                    nextRepeat = 0;
                    repeated = false;
                    continue;
                }
                nextRepeat = 0;
                repeated = false;
                return key;
            }
        }

        const bool* keys = SDL_GetKeyboardState(nullptr);
        const bool held = keys[SDL_SCANCODE_RETURN] || keys[SDL_SCANCODE_KP_ENTER] ||
            keys[SDL_SCANCODE_SPACE] || (SDL_GetMouseState(nullptr, nullptr) & SDL_BUTTON_LMASK);
        if (!held)
        {
            nextRepeat = 0;
            repeated = false;
        }
        else
        {
            const uint64_t now = SDL_GetTicks();
            if (nextRepeat == 0)
                nextRepeat = now + initialDelay;
            else if (now >= nextRepeat)
            {
                repeated = true;
                nextRepeat = now + repeatInterval;
                return SDLK_RETURN;
            }
        }
        SDL_Delay(20);
    }
}


void talk_1(GameRuntime& game, const std::string& talkstr, int headnum, int dismode)
{
    int headx, heady, diagx, diagy;
    switch (dismode)
    {
    case 0:
        headx = 40;
        heady = 85;
        diagx = 100;
        diagy = 30;
        break;
    case 1:
        headx = 546;
        heady = CENTER_Y * 2 - 75;
        diagx = 10;
        diagy = CENTER_Y * 2 - 130;
        break;
    case 2:
        headx = -1;
        heady = -1;
        diagx = 100;
        diagy = 30;
        break;
    case 5:
        headx = 40;
        heady = CENTER_Y * 2 - 75;
        diagx = 100;
        diagy = CENTER_Y * 2 - 130;
        break;
    case 4:
        headx = 546;
        heady = 85;
        diagx = 10;
        diagy = 30;
        break;
    default:
        headx = -1;
        heady = -1;
        diagx = 100;
        diagy = CENTER_Y * 2 - 130;
        break;
    }
    DrawRectangleWithoutFrame(game, screen, 0, diagy - 10, CENTER_X * 2, 120, 0, 60);
    if (headx > 0)
    {
        DrawHeadPic(game, headnum, headx, heady);
    }

    // 分行
    std::vector<std::string> lines;
    std::string cur;
    int l = 0;
    for (size_t i = 0; i < talkstr.size();)
    {
        if (talkstr[i] == '*')
        {
            if (!cur.empty())
            {
                lines.push_back(cur);
            }
            cur.clear();
            l = 0;
            i++;
            continue;
        }
        int fl = utf8follow(talkstr[i]);
        if ((uint8_t)talkstr[i] >= 0xE0)
        {
            l += 2;
        }
        else
        {
            l += 1;
        }
        cur += talkstr.substr(i, fl);
        i += fl;
        if (l >= 48)
        {
            lines.push_back(cur);
            cur.clear();
            l = 0;
        }
    }
    if (!cur.empty())
    {
        lines.push_back(cur);
    }

    int li = 0;
    for (size_t i = 0; i < lines.size(); i++)
    {
        DrawShadowText(game, lines[i], diagx + 20, diagy + li * 22, ColColor(game, 0xFF), ColColor(game, 0));
        li++;
        if (li >= 4 && i < lines.size() - 1)
        {
            UpdateScreen(game, screen, 0, 0, ScreenWidth(), ScreenHeight());
            int key;
            do
            {
                key = WaitDialogueAdvance(game);
            } while (key == SDLK_LEFT || key == SDLK_RIGHT || key == SDLK_UP || key == SDLK_DOWN);
            Redraw(game);
            DrawRectangleWithoutFrame(game, screen, 0, diagy - 10, CENTER_X * 2, 120, 0, 60);
            if (headx > 0)
            {
                DrawHeadPic(game, headnum, headx, heady);
            }
            li = 0;
        }
    }
    UpdateScreen(game, screen, 0, 0, ScreenWidth(), ScreenHeight());
    int key;
    do
    {
        key = WaitDialogueAdvance(game);
    } while (key == SDLK_LEFT || key == SDLK_RIGHT || key == SDLK_UP || key == SDLK_DOWN);
    Redraw(game);
}

int EnterNumber(GameRuntime& game, int MinValue, int MaxValue, int x, int y, int Default)
{
    CleanKeyValue();
    int Value = Default;
    if (MinValue < -32768)
    {
        MinValue = -32768;
    }
    if (MaxValue > 32767)
    {
        MaxValue = 32767;
    }

    // 13个按钮：0-9=数字, 10=±, 11=←, 12=AC, 13=OK
    std::string str[14];
    SDL_Rect Button[14];
    for (int i = 0; i <= 9; i++)
    {
        str[i] = std::to_string(i);
        Button[i].x = x + (i + 2) % 3 * 35 + 20;
        Button[i].y = y + (3 - (i + 2) / 3) * 30 + 50;
        Button[i].w = 25;
        Button[i].h = 23;
    }
    str[10] = "  ±";
    Button[10].x = x + 20;
    Button[10].y = y + 140;
    Button[10].w = 60;
    Button[10].h = 23;
    str[11] = "←";
    Button[11].x = x + 125;
    Button[11].y = y + 50;
    Button[11].w = 35;
    Button[11].h = 23;
    str[12] = "AC";
    Button[12].x = x + 125;
    Button[12].y = y + 80;
    Button[12].w = 35;
    Button[12].h = 23;
    str[13] = "OK";
    Button[13].x = x + 125;
    Button[13].y = y + 110;
    Button[13].w = 35;
    Button[13].h = 53;
    int highButton = 13;

    // 绘制底板和按钮框
    DrawRectangle(game, screen, x, y, 180, 180, 0, ColColor(game, 255), 50);
    DrawRectangle(game, screen, x + 20, y + 10, 140, 23, 0, ColColor(game, 255), 75);
    for (int i = 0; i <= highButton; i++)
    {
        DrawRectangle(game, screen, Button[i].x, Button[i].y, Button[i].w, Button[i].h, 0, ColColor(game, 255), 50);
    }
    UpdateAllScreen(game);
    RecordFreshScreen(game, x, y, 181, 181);

    // 显示范围提示
    auto strv = std::format("{}~{}", MinValue, MaxValue);
    DrawTextWithRect(game, strv, x, y - 35, DrawLength(strv) * 10 + 7, ColColor(game, 0x21), ColColor(game, 0x27));

    int menu = -1;
    int sure = 0;    // 1=键盘, 2=鼠标
    int pvalue = -1;
    int pmenu = -1;

    while (SDL_PollEvent(&event) || true)
    {
        CheckBasicEvent(game);
        switch (event.type)
        {
        case SDL_EVENT_KEY_UP:
            if (event.key.key >= SDLK_0 && event.key.key <= SDLK_9)
            {
                menu = event.key.key - SDLK_0;
            }
            else if (event.key.key >= SDLK_KP_1 && event.key.key <= SDLK_KP_9)
            {
                menu = event.key.key - SDLK_KP_1 + 1;
            }
            else if (event.key.key == SDLK_KP_0)
            {
                menu = 0;
            }
            else if (event.key.key == SDLK_MINUS || event.key.key == SDLK_KP_MINUS)
            {
                menu = 10;
            }
            else if (event.key.key == SDLK_DELETE || event.key.key == SDLK_BACKSPACE)
            {
                menu = 11;
            }
            else if (event.key.key == SDLK_RETURN || event.key.key == SDLK_SPACE || event.key.key == SDLK_KP_ENTER)
            {
                menu = highButton;
            }
            sure = 1;
            break;
        case SDL_EVENT_MOUSE_MOTION:
            menu = -1;
            for (int i = 0; i <= highButton; i++)
            {
                if (MouseInRegion(Button[i].x, Button[i].y, Button[i].w, Button[i].h))
                {
                    menu = i;
                    break;
                }
            }
            break;
        case SDL_EVENT_MOUSE_BUTTON_UP:
            if (event.button.button == SDL_BUTTON_LEFT)
            {
                menu = -1;
                for (int i = 0; i <= highButton; i++)
                {
                    if (MouseInRegion(Button[i].x, Button[i].y, Button[i].w, Button[i].h))
                    {
                        menu = i;
                        break;
                    }
                }
                if (menu >= 0 && menu <= highButton)
                {
                    sure = 2;
                }
            }
            break;
        }
        // 刷新界面
        if (Value != pvalue || menu != pmenu)
        {
            LoadFreshScreen(game, x, y, 181, 181);
            auto vbuf = std::format("{:6d}", Value);
            DrawShadowText(game, vbuf, x + 80, y + 10, ColColor(game, 0x64), ColColor(game, 0x66));
            if (menu >= 0 && menu <= highButton)
            {
                DrawRectangle(game, screen, Button[menu].x, Button[menu].y, Button[menu].w, Button[menu].h,
                    ColColor(game, VisualRandom() % 20), ColColor(game, 255), 50);
            }
            for (int i = 0; i <= highButton; i++)
            {
                DrawShadowText(game, str[i], Button[i].x + 8, Button[i].y + Button[i].h / 2 - 11,
                    ColColor(game, 5), ColColor(game, 7));
            }
            UpdateAllScreen(game);
            pvalue = Value;
            pmenu = menu;
        }
        CleanKeyValue();
        // 计算数值变化
        if (sure > 0)
        {
            if (menu >= 0 && menu <= 9)
            {
                if ((double)Value * 10 < 1E5)
                {
                    Value = 10 * Value + menu;
                }
            }
            else if (menu == 10)
            {
                Value = -Value;
            }
            else if (menu == 11)
            {
                Value = Value / 10;
            }
            else if (menu == 12)
            {
                Value = 0;
            }
            else if (menu == highButton)
            {
                break;
            }
            if (sure == 1)
            {
                menu = -1;
            }
        }
        sure = 0;
        SDL_Delay(25);
    }
    int Result = RegionParameter(Value, MinValue, MaxValue);
    if (Result != Value)
    {
        Redraw(game);
        UpdateAllScreen(game);
        auto msg = std::format("依據範圍自動調整為{}！", Result);
        DrawTextWithRect(game, msg, x, y, DrawLength(msg) * 10 + 7, ColColor(game, 0x64), ColColor(game, 0x66));
        WaitAnyKey(game);
    }
    CleanKeyValue();
    return Result;
}

void PlayEnding(GameRuntime& game, const EndingEvent& ending)
{
    Redraw(game);
    std::string str = ending.text;
    if (str.empty())
    {
        return;
    }
    int len = (int)str.size();
    int x = 30, y = 80;
    DrawRectangleWithoutFrame(game, screen, 0, 0, CENTER_X * 2, CENTER_Y * 2, 0, 60);
    std::string line;
    for (int i = 0; i <= len; i++)
    {
        if (i == len || str[i] == '\r')
        {
            if (!line.empty())
            {
                DrawShadowText(game, line, x, y, ColColor(game, 0xFF), ColColor(game, 0xFF));
                UpdateScreen(game, screen, 0, 0, ScreenWidth(), ScreenHeight());
                y += 25;
            }
            line.clear();
            if (i < len && str[i] == '\r' && i + 1 < len && str[i + 1] == '\n')
            {
                i++;
            }
        }
        else if (str[i] == '*')
        {
            y = 80;
            Redraw(game);
            WaitAnyKey(game);
            DrawRectangleWithoutFrame(game, screen, 0, 0, CENTER_X * 2, CENTER_Y * 2, 0, 60);
        }
        else if (str[i] != '\n')
        {
            line += str[i];
        }
    }
    WaitAnyKey(game);
}

void PlayExtendedDialogue(GameRuntime& game, const ExtendedDialogueEvent& dialogue)
{
    const int headnum = dialogue.head, showhead = dialogue.showHead;
    int place = dialogue.place, color = dialogue.color;
    const int RowSpacing = 25;
    const int ColSpacing = 20;
    const int MaxRow = 5;
    const int ExpressionMin = 412;
    const int ExpressionMax = 429;
    const std::string FullNameCode = "&&";
    const std::string SurNameCode = "$$";
    const std::string GivenNameCode = "%%";
    const std::string WaitAnyKeyCode = "@@";
    const std::string DelayCode = "##";
    const std::string NextLineCode = "**";
    const std::string ChangeColorCode = "^";

    int MaxCol = 25;
    MaxCol = (int)((CENTER_X * 2 - (768 - MaxCol * ColSpacing)) / ColSpacing);

    int Frame_X = 50;
    int Frame_Y = CENTER_Y * 2 - 180;
    int Talk_X = Frame_X + 50;
    int Talk_Y = Frame_Y + 35;
    int Talk_W = MaxCol;
    int Talk_H = MaxRow;
    int Name_X = Talk_X;
    int Name_Y = Frame_Y + 7;
    int Head_X = 30, Head_Y = CENTER_Y * 2 - 120;

    if (place > 2)
    {
        place = 5 - place;
    }
    if (place == 0)
    {
        Head_X = 30;
        Head_Y = CENTER_Y * 2 - 120;
    }
    else if (place == 1)
    {
        Head_X = CENTER_X * 2 - 200;
        Head_Y = CENTER_Y * 2 - 120;
        Talk_X = 30;
        Name_X = Talk_X;
        Name_Y = Frame_Y + 7;
    }
    else if (place == 2)
    {
        Talk_X = Frame_X + 70;
    }

    // 特殊颜色值
    switch (color)
    {
    case 0: color = 28515; break;
    case 1: color = 28421; break;
    case 2: color = 28435; break;
    case 3: color = 28563; break;
    case 4: color = 28466; break;
    case 5: color = 28450; break;
    }
    uint8_t ForeGroundCol = color & 0xFF;
    uint8_t BackGroundCol = (color & 0xFF00) >> 8;

    std::string TalkStr = " " + dialogue.text;
    const auto& NameStr = dialogue.name;

    // 显示对话
    Redraw(game);
    uint32_t DrawForeGroundCol = ColColor(game, ForeGroundCol);
    uint32_t DrawBackGroundCol = ColColor(game, BackGroundCol);
    int len = (int)TalkStr.size();
    int I = 0;    // 0-based index in C++
    CleanKeyValue();
    while (true)
    {
        Redraw(game);
        DrawRectangleWithoutFrame(game, screen, 0, Frame_Y, CENTER_X * 2, 170, 0, 40);
        if (showhead == 0 && headnum >= 0)
        {
            DrawHeadPic(game, headnum, Head_X, Head_Y);
        }
        if (!NameStr.empty() || showhead != 0)
        {
            DrawShadowText(game, NameStr, Name_X, Name_Y, ColColor(game, 5), ColColor(game, 7));
        }
        UpdateAllScreen(game);

        int ix = 0, iy = 0;
        bool skipSync = false;
        while (SDL_PollEvent(&event) || true)
        {
            CheckBasicEvent(game);
            // ESC / 右键 - 跳过
            if ((event.type == SDL_EVENT_KEY_UP && event.key.key == SDLK_ESCAPE) || (event.type == SDL_EVENT_MOUSE_BUTTON_UP && event.button.button == SDL_BUTTON_RIGHT))
            {
                skipSync = true;
                SkipTalk = 1;
                break;
            }
            // Enter/Space/左键 - 加速
            if ((event.type == SDL_EVENT_KEY_UP && (event.key.key == SDLK_RETURN || event.key.key == SDLK_SPACE)) || (event.type == SDL_EVENT_MOUSE_BUTTON_UP && event.button.button == SDL_BUTTON_LEFT))
            {
                skipSync = true;
                SkipTalk = 0;
            }
            if (!(ix < Talk_W && iy < Talk_H && I < len))
            {
                break;
            }

            // 检查@@等待按键
            if (I + 1 < len && TalkStr.substr(I, 2) == WaitAnyKeyCode)
            {
                I += 2;
                WaitDialogueAdvance(game);
                continue;
            }
            // 检查##延时
            if (I + 1 < len && TalkStr.substr(I, 2) == DelayCode)
            {
                I += 2;
                SDL_Delay(500);
                continue;
            }
            // 检查**换行
            if (I + 1 < len && TalkStr.substr(I, 2) == NextLineCode)
            {
                iy++;
                ix = 0;
                I += 2;
                if (iy >= Talk_H)
                {
                    if (I < len)
                    {
                        WaitDialogueAdvance(game);
                    }
                    break;
                }
                continue;
            }
            // 检查颜色更换 ^0-^5
            bool changed = false;
            for (int i2 = 0; i2 <= 5; i2++)
            {
                char code[3] = { '^', (char)('0' + i2), 0 };
                if (I + 1 < len && TalkStr.substr(I, 2) == code)
                {
                    DrawBackGroundCol = ColColor(game, 0x6F);
                    switch (i2)
                    {
                    case 0: DrawForeGroundCol = ColColor(game, 0x63); break;
                    case 1: DrawForeGroundCol = ColColor(game, 0x05); break;
                    case 2: DrawForeGroundCol = ColColor(game, 0x13); break;
                    case 3: DrawForeGroundCol = ColColor(game, 0x93); break;
                    case 4: DrawForeGroundCol = ColColor(game, 0x32); break;
                    case 5: DrawForeGroundCol = ColColor(game, 0x22); break;
                    }
                    I += 2;
                    changed = true;
                    break;
                }
            }
            if (changed)
            {
                continue;
            }
            // 检查^^ 恢复默认颜色
            if (I + 1 < len && TalkStr.substr(I, 2) == "^^")
            {
                DrawBackGroundCol = ColColor(game, BackGroundCol);
                DrawForeGroundCol = ColColor(game, ForeGroundCol);
                I += 2;
                continue;
            }
            // 写字符
            if (I < len)
            {
                int len_utf8 = utf8follow(TalkStr[I]);
                std::string tempstr = TalkStr.substr(I, len_utf8);
                int xtemp = Talk_X + ColSpacing * ix;
                // Pascal: uint16(tempstr[1]) < $1000 始终为真, 所有字符都 +5
                xtemp += 5;
                DrawShadowText(game, tempstr, xtemp, Talk_Y + RowSpacing * iy, DrawForeGroundCol, DrawBackGroundCol);
                I += len_utf8;
            }
            if (!skipSync && SkipTalk == 0)
            {
                SDL_Delay(5);
                UpdateAllScreen(game);
            }
            ix++;
            if (ix >= Talk_W || iy >= Talk_H)
            {
                ix = 0;
                iy++;
                if (iy >= Talk_H)
                {
                    if (I < len)
                    {
                        UpdateAllScreen(game);
                        if (SkipTalk == 0)
                        {
                            WaitDialogueAdvance(game);
                            if (skipSync)
                            {
                                WaitDialogueAdvance(game);
                            }
                            skipSync = false;
                        }
                    }
                    UpdateAllScreen(game);
                    break;
                }
            }
        }
        if (I >= len)
        {
            break;
        }
    }
    UpdateAllScreen(game);
    if (SkipTalk == 0)
    {
        WaitDialogueAdvance(game);
        if (false)
        {
            WaitDialogueAdvance(game);    // skipSync is local, already handled
        }
    }
}
