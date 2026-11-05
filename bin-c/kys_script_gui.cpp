#include "kys_gui_context.h"
#include "kys_script_gui.h"
#include "kys_frontend.h"
#include "kys_draw.h"
#include "kys_engine.h"
#include "kys_main.h"
#include <algorithm>
#include <format>
#include <cstring>

namespace kysppc
{

void playSceneAnimation(GuiContext& game, const SceneAnimationEvent& animation)
{
    if (!animation.scene || !game.gui->surfaces().screen) return;
    auto image = *animation.scene;
    initialScene(game, image, 0);
    auto draw = [&](int milliseconds) {
        checkBasicEvent(game);
        drawScene(game, image);
        updateScreen(game, game.gui->surfaces().screen, 0, 0, screenWidth(*game.gui), screenHeight(*game.gui));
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
            initialScene(game, image, 1);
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
            image.picture = game.content.beginWalkPic + image.face * 7 + image.step;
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

void playScriptNotice(GuiContext& game, const ScriptNoticeEvent& notice)
{
    const bool hasName = !notice.name.empty();
    const int width = hasName ? 145 : 220;
    const int x = game.gui->centerX - width / 2;
    drawRectangle(game, game.gui->surfaces().screen, x, 98, width, notice.detail.empty() ? (hasName ? 51 : 26) : 76, 0, colColor(game, 255), 50);
    if (hasName) drawShadowText(game, notice.name, x + 5, 100, colColor(game, 0x21), colColor(game, 0x23));
    drawShadowText(game, notice.label, x + 5, hasName ? 125 : 100, colColor(game, 5), colColor(game, 7));
    if (notice.amount) drawEngShadowText(game, std::format("{:4d}", *notice.amount), x + width - 50, hasName ? 125 : 100, colColor(game, 0x64), colColor(game, 0x66));
    if (!notice.detail.empty()) drawShadowText(game, notice.detail, x + 5, 150, colColor(game, 0x64), colColor(game, 0x66));
    updateAllScreen(game);
    waitAnyKey(game);
    redraw(game);
}

static int waitDialogueAdvance(GuiContext& game)
{
    static uint64_t nextRepeat = 0;
    static bool repeated = false;
    constexpr uint64_t initialDelay = 650;
    constexpr uint64_t repeatInterval = 350;

    while (true)
    {
        while (SDL_PollEvent(&game.gui->event))
        {
            checkBasicEvent(game);
            if (game.gui->event.type == SDL_EVENT_WINDOW_FOCUS_LOST)
            {
                nextRepeat = 0;
                repeated = false;
            }
            if (game.gui->event.type == SDL_EVENT_KEY_UP || game.gui->event.type == SDL_EVENT_MOUSE_BUTTON_UP)
            {
                const bool confirm = (game.gui->event.type == SDL_EVENT_KEY_UP &&
                    (game.gui->event.key.key == SDLK_RETURN || game.gui->event.key.key == SDLK_KP_ENTER || game.gui->event.key.key == SDLK_SPACE)) ||
                    (game.gui->event.type == SDL_EVENT_MOUSE_BUTTON_UP && game.gui->event.button.button == SDL_BUTTON_LEFT);
                int key = game.gui->event.key.key;
                if (game.gui->event.type == SDL_EVENT_MOUSE_BUTTON_UP)
                {
                    key = 0;
                    if (game.gui->event.button.button == SDL_BUTTON_LEFT)
                    {
                        key = SDLK_SPACE;
                        if (game.gui->cellPhone == 1)
                        {
                            int x, y;
                            getMouseState(*game.gui, x, y);
                            if (x > game.gui->centerX * 2 - 100 && y < 100)
                                key = SDLK_Y;
                        }
                    }
                    else if (game.gui->event.button.button == SDL_BUTTON_RIGHT)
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

void playDialogue(GuiContext& game, const std::string& talkstr, int headnum, int dismode)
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
        heady = game.gui->centerY * 2 - 75;
        diagx = 10;
        diagy = game.gui->centerY * 2 - 130;
        break;
    case 2:
        headx = -1;
        heady = -1;
        diagx = 100;
        diagy = 30;
        break;
    case 5:
        headx = 40;
        heady = game.gui->centerY * 2 - 75;
        diagx = 100;
        diagy = game.gui->centerY * 2 - 130;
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
        diagy = game.gui->centerY * 2 - 130;
        break;
    }
    drawRectangleWithoutFrame(game, game.gui->surfaces().screen, 0, diagy - 10, game.gui->centerX * 2, 120, 0, 60);
    if (headx > 0)
    {
        drawHeadPic(game, headnum, headx, heady);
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
        drawShadowText(game, lines[i], diagx + 20, diagy + li * 22, colColor(game, 0xFF), colColor(game, 0));
        li++;
        if (li >= 4 && i < lines.size() - 1)
        {
            updateScreen(game, game.gui->surfaces().screen, 0, 0, screenWidth(*game.gui), screenHeight(*game.gui));
            int key;
            do
            {
                key = waitDialogueAdvance(game);
            } while (key == SDLK_LEFT || key == SDLK_RIGHT || key == SDLK_UP || key == SDLK_DOWN);
            redraw(game);
            drawRectangleWithoutFrame(game, game.gui->surfaces().screen, 0, diagy - 10, game.gui->centerX * 2, 120, 0, 60);
            if (headx > 0)
            {
                drawHeadPic(game, headnum, headx, heady);
            }
            li = 0;
        }
    }
    updateScreen(game, game.gui->surfaces().screen, 0, 0, screenWidth(*game.gui), screenHeight(*game.gui));
    int key;
    do
    {
        key = waitDialogueAdvance(game);
    } while (key == SDLK_LEFT || key == SDLK_RIGHT || key == SDLK_UP || key == SDLK_DOWN);
    redraw(game);
}

int enterNumber(GuiContext& game, int minValue, int maxValue, int x, int y, int initialValue)
{
    cleanKeyValue(*game.gui);
    int value = initialValue;
    if (minValue < -32768)
    {
        minValue = -32768;
    }
    if (maxValue > 32767)
    {
        maxValue = 32767;
    }

    // 13个按钮：0-9=数字, 10=±, 11=←, 12=AC, 13=OK
    std::string str[14];
    SDL_Rect buttons[14];
    for (int i = 0; i <= 9; i++)
    {
        str[i] = std::to_string(i);
        buttons[i].x = x + (i + 2) % 3 * 35 + 20;
        buttons[i].y = y + (3 - (i + 2) / 3) * 30 + 50;
        buttons[i].w = 25;
        buttons[i].h = 23;
    }
    str[10] = "  ±";
    buttons[10].x = x + 20;
    buttons[10].y = y + 140;
    buttons[10].w = 60;
    buttons[10].h = 23;
    str[11] = "←";
    buttons[11].x = x + 125;
    buttons[11].y = y + 50;
    buttons[11].w = 35;
    buttons[11].h = 23;
    str[12] = "AC";
    buttons[12].x = x + 125;
    buttons[12].y = y + 80;
    buttons[12].w = 35;
    buttons[12].h = 23;
    str[13] = "OK";
    buttons[13].x = x + 125;
    buttons[13].y = y + 110;
    buttons[13].w = 35;
    buttons[13].h = 53;
    int lastButton = 13;

    // 绘制底板和按钮框
    drawRectangle(game, game.gui->surfaces().screen, x, y, 180, 180, 0, colColor(game, 255), 50);
    drawRectangle(game, game.gui->surfaces().screen, x + 20, y + 10, 140, 23, 0, colColor(game, 255), 75);
    for (int i = 0; i <= lastButton; i++)
    {
        drawRectangle(game, game.gui->surfaces().screen, buttons[i].x, buttons[i].y, buttons[i].w, buttons[i].h, 0, colColor(game, 255), 50);
    }
    updateAllScreen(game);
    recordFreshScreen(game, x, y, 181, 181);

    // 显示范围提示
    auto strv = std::format("{}~{}", minValue, maxValue);
    drawTextWithRect(game, strv, x, y - 35, drawLength(strv) * 10 + 7, colColor(game, 0x21), colColor(game, 0x27));

    int menu = -1;
    int sure = 0;    // 1=键盘, 2=鼠标
    int previousValue = -1;
    int previousMenu = -1;

    while (SDL_PollEvent(&game.gui->event) || true)
    {
        checkBasicEvent(game);
        switch (game.gui->event.type)
        {
        case SDL_EVENT_KEY_UP:
            if (game.gui->event.key.key >= SDLK_0 && game.gui->event.key.key <= SDLK_9)
            {
                menu = game.gui->event.key.key - SDLK_0;
            }
            else if (game.gui->event.key.key >= SDLK_KP_1 && game.gui->event.key.key <= SDLK_KP_9)
            {
                menu = game.gui->event.key.key - SDLK_KP_1 + 1;
            }
            else if (game.gui->event.key.key == SDLK_KP_0)
            {
                menu = 0;
            }
            else if (game.gui->event.key.key == SDLK_MINUS || game.gui->event.key.key == SDLK_KP_MINUS)
            {
                menu = 10;
            }
            else if (game.gui->event.key.key == SDLK_DELETE || game.gui->event.key.key == SDLK_BACKSPACE)
            {
                menu = 11;
            }
            else if (game.gui->event.key.key == SDLK_RETURN || game.gui->event.key.key == SDLK_SPACE || game.gui->event.key.key == SDLK_KP_ENTER)
            {
                menu = lastButton;
            }
            sure = 1;
            break;
        case SDL_EVENT_MOUSE_MOTION:
            menu = -1;
            for (int i = 0; i <= lastButton; i++)
            {
                if (mouseInRegion(*game.gui, buttons[i].x, buttons[i].y, buttons[i].w, buttons[i].h))
                {
                    menu = i;
                    break;
                }
            }
            break;
        case SDL_EVENT_MOUSE_BUTTON_UP:
            if (game.gui->event.button.button == SDL_BUTTON_LEFT)
            {
                menu = -1;
                for (int i = 0; i <= lastButton; i++)
                {
                    if (mouseInRegion(*game.gui, buttons[i].x, buttons[i].y, buttons[i].w, buttons[i].h))
                    {
                        menu = i;
                        break;
                    }
                }
                if (menu >= 0 && menu <= lastButton)
                {
                    sure = 2;
                }
            }
            break;
        }
        // 刷新界面
        if (value != previousValue || menu != previousMenu)
        {
            loadFreshScreen(game, x, y, 181, 181);
            auto vbuf = std::format("{:6d}", value);
            drawShadowText(game, vbuf, x + 80, y + 10, colColor(game, 0x64), colColor(game, 0x66));
            if (menu >= 0 && menu <= lastButton)
            {
                drawRectangle(game, game.gui->surfaces().screen, buttons[menu].x, buttons[menu].y, buttons[menu].w, buttons[menu].h,
                    colColor(game, visualRandom() % 20), colColor(game, 255), 50);
            }
            for (int i = 0; i <= lastButton; i++)
            {
                drawShadowText(game, str[i], buttons[i].x + 8, buttons[i].y + buttons[i].h / 2 - 11,
                    colColor(game, 5), colColor(game, 7));
            }
            updateAllScreen(game);
            previousValue = value;
            previousMenu = menu;
        }
        cleanKeyValue(*game.gui);
        // 计算数值变化
        if (sure > 0)
        {
            if (menu >= 0 && menu <= 9)
            {
                if ((double)value * 10 < 1E5)
                {
                    value = 10 * value + menu;
                }
            }
            else if (menu == 10)
            {
                value = -value;
            }
            else if (menu == 11)
            {
                value = value / 10;
            }
            else if (menu == 12)
            {
                value = 0;
            }
            else if (menu == lastButton)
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
    int result = regionParameter(value, minValue, maxValue);
    if (result != value)
    {
        redraw(game);
        updateAllScreen(game);
        auto msg = std::format("依據範圍自動調整為{}！", result);
        drawTextWithRect(game, msg, x, y, drawLength(msg) * 10 + 7, colColor(game, 0x64), colColor(game, 0x66));
        waitAnyKey(game);
    }
    cleanKeyValue(*game.gui);
    return result;
}

void playEnding(GuiContext& game, const EndingEvent& ending)
{
    redraw(game);
    std::string str = ending.text;
    if (str.empty())
    {
        return;
    }
    int len = (int)str.size();
    int x = 30, y = 80;
    drawRectangleWithoutFrame(game, game.gui->surfaces().screen, 0, 0, game.gui->centerX * 2, game.gui->centerY * 2, 0, 60);
    std::string line;
    for (int i = 0; i <= len; i++)
    {
        if (i == len || str[i] == '\r')
        {
            if (!line.empty())
            {
                drawShadowText(game, line, x, y, colColor(game, 0xFF), colColor(game, 0xFF));
                updateScreen(game, game.gui->surfaces().screen, 0, 0, screenWidth(*game.gui), screenHeight(*game.gui));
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
            redraw(game);
            waitAnyKey(game);
            drawRectangleWithoutFrame(game, game.gui->surfaces().screen, 0, 0, game.gui->centerX * 2, game.gui->centerY * 2, 0, 60);
        }
        else if (str[i] != '\n')
        {
            line += str[i];
        }
    }
    waitAnyKey(game);
}

void playExtendedDialogue(GuiContext& game, const ExtendedDialogueEvent& dialogue)
{
    const int headnum = dialogue.head, showhead = dialogue.showHead;
    int place = dialogue.place, color = dialogue.color;
    const int rowSpacing = 25;
    const int colSpacing = 20;
    const int maxRow = 5;
    const int expressionMin = 412;
    const int expressionMax = 429;
    const std::string fullNameCode = "&&";
    const std::string surNameCode = "$$";
    const std::string givenNameCode = "%%";
    const std::string waitAnyKeyCode = "@@";
    const std::string delayCode = "##";
    const std::string nextLineCode = "**";
    const std::string changeColorCode = "^";

    int maxCol = 25;
    maxCol = (int)((game.gui->centerX * 2 - (768 - maxCol * colSpacing)) / colSpacing);

    int frameX = 50;
    int frameY = game.gui->centerY * 2 - 180;
    int talkX = frameX + 50;
    int talkY = frameY + 35;
    int talkW = maxCol;
    int talkH = maxRow;
    int nameX = talkX;
    int nameY = frameY + 7;
    int headX = 30, Head_Y = game.gui->centerY * 2 - 120;

    if (place > 2)
    {
        place = 5 - place;
    }
    if (place == 0)
    {
        headX = 30;
        Head_Y = game.gui->centerY * 2 - 120;
    }
    else if (place == 1)
    {
        headX = game.gui->centerX * 2 - 200;
        Head_Y = game.gui->centerY * 2 - 120;
        talkX = 30;
        nameX = talkX;
        nameY = frameY + 7;
    }
    else if (place == 2)
    {
        talkX = frameX + 70;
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
    uint8_t foreGroundCol = color & 0xFF;
    uint8_t backGroundCol = (color & 0xFF00) >> 8;

    std::string talkStr = " " + dialogue.text;
    const auto& nameStr = dialogue.name;

    // 显示对话
    redraw(game);
    uint32_t drawForeGroundCol = colColor(game, foreGroundCol);
    uint32_t drawBackGroundCol = colColor(game, backGroundCol);
    int len = (int)talkStr.size();
    int i = 0;    // 0-based index in C++
    cleanKeyValue(*game.gui);
    while (true)
    {
        redraw(game);
        drawRectangleWithoutFrame(game, game.gui->surfaces().screen, 0, frameY, game.gui->centerX * 2, 170, 0, 40);
        if (showhead == 0 && headnum >= 0)
        {
            drawHeadPic(game, headnum, headX, Head_Y);
        }
        if (!nameStr.empty() || showhead != 0)
        {
            drawShadowText(game, nameStr, nameX, nameY, colColor(game, 5), colColor(game, 7));
        }
        updateAllScreen(game);

        int ix = 0, iy = 0;
        bool skipSync = false;
        while (SDL_PollEvent(&game.gui->event) || true)
        {
            checkBasicEvent(game);
            // ESC / 右键 - 跳过
            if ((game.gui->event.type == SDL_EVENT_KEY_UP && game.gui->event.key.key == SDLK_ESCAPE) || (game.gui->event.type == SDL_EVENT_MOUSE_BUTTON_UP && game.gui->event.button.button == SDL_BUTTON_RIGHT))
            {
                skipSync = true;
                game.gui->skipTalk = 1;
                break;
            }
            // Enter/Space/左键 - 加速
            if ((game.gui->event.type == SDL_EVENT_KEY_UP && (game.gui->event.key.key == SDLK_RETURN || game.gui->event.key.key == SDLK_SPACE)) || (game.gui->event.type == SDL_EVENT_MOUSE_BUTTON_UP && game.gui->event.button.button == SDL_BUTTON_LEFT))
            {
                skipSync = true;
                game.gui->skipTalk = 0;
            }
            if (!(ix < talkW && iy < talkH && i < len))
            {
                break;
            }

            // 检查@@等待按键
            if (i + 1 < len && talkStr.substr(i, 2) == waitAnyKeyCode)
            {
                i += 2;
                waitDialogueAdvance(game);
                continue;
            }
            // 检查##延时
            if (i + 1 < len && talkStr.substr(i, 2) == delayCode)
            {
                i += 2;
                SDL_Delay(500);
                continue;
            }
            // 检查**换行
            if (i + 1 < len && talkStr.substr(i, 2) == nextLineCode)
            {
                iy++;
                ix = 0;
                i += 2;
                if (iy >= talkH)
                {
                    if (i < len)
                    {
                        waitDialogueAdvance(game);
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
                if (i + 1 < len && talkStr.substr(i, 2) == code)
                {
                    drawBackGroundCol = colColor(game, 0x6F);
                    switch (i2)
                    {
                    case 0: drawForeGroundCol = colColor(game, 0x63); break;
                    case 1: drawForeGroundCol = colColor(game, 0x05); break;
                    case 2: drawForeGroundCol = colColor(game, 0x13); break;
                    case 3: drawForeGroundCol = colColor(game, 0x93); break;
                    case 4: drawForeGroundCol = colColor(game, 0x32); break;
                    case 5: drawForeGroundCol = colColor(game, 0x22); break;
                    }
                    i += 2;
                    changed = true;
                    break;
                }
            }
            if (changed)
            {
                continue;
            }
            // 检查^^ 恢复默认颜色
            if (i + 1 < len && talkStr.substr(i, 2) == "^^")
            {
                drawBackGroundCol = colColor(game, backGroundCol);
                drawForeGroundCol = colColor(game, foreGroundCol);
                i += 2;
                continue;
            }
            // 写字符
            if (i < len)
            {
                int len_utf8 = utf8follow(talkStr[i]);
                std::string tempstr = talkStr.substr(i, len_utf8);
                int xtemp = talkX + colSpacing * ix;
                // Pascal: uint16(tempstr[1]) < $1000 始终为真, 所有字符都 +5
                xtemp += 5;
                drawShadowText(game, tempstr, xtemp, talkY + rowSpacing * iy, drawForeGroundCol, drawBackGroundCol);
                i += len_utf8;
            }
            if (!skipSync && game.gui->skipTalk == 0)
            {
                SDL_Delay(5);
                updateAllScreen(game);
            }
            ix++;
            if (ix >= talkW || iy >= talkH)
            {
                ix = 0;
                iy++;
                if (iy >= talkH)
                {
                    if (i < len)
                    {
                        updateAllScreen(game);
                        if (game.gui->skipTalk == 0)
                        {
                            waitDialogueAdvance(game);
                            if (skipSync)
                            {
                                waitDialogueAdvance(game);
                            }
                            skipSync = false;
                        }
                    }
                    updateAllScreen(game);
                    break;
                }
            }
        }
        if (i >= len)
        {
            break;
        }
    }
    updateAllScreen(game);
    if (game.gui->skipTalk == 0)
    {
        waitDialogueAdvance(game);
        if (false)
        {
            waitDialogueAdvance(game);    // skipSync is local, already handled
        }
    }
}

} // namespace kysppc
