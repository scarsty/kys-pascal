#include "kys_gui_resources.h"
#include "kys_gui_context.h"
#include "kys_frontend.h"
#include "kys_draw.h"
#include "kys_engine_draw.h"
#include "kys_gui_utils.h"
#include <algorithm>
#include <format>
#include <cstring>

namespace kysppc
{

void GuiSession::playSceneAnimation(const SceneAnimationEvent& animation)
{
    if (!animation.scene || !render.surfaces().screen) return;
    auto image = *animation.scene;
    auto sceneBackground = render.background([&]
        {
            render.drawScene(image);
        });
    render.initialScene(image, 0);
    auto draw = [&](int milliseconds) {
        input.checkBasicEvent();
        render.updateAllScreen();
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
            render.initialScene(image, 1);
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
            image.picture = view.content.beginWalkPic + image.face * 7 + image.step;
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

void GuiSession::playScriptNotice(const ScriptNoticeEvent& notice)
{
    const bool hasName = !notice.name.empty();
    const int width = hasName ? 145 : 220;
    const int x = preferences.centerX - width / 2;
    auto noticePaint = [&]
    {
        render.drawRectangle(render.surfaces().screen, x, 98, width, notice.detail.empty() ? (hasName ? 51 : 26) : 76, 0, render.colColor(255), 50);
        if (hasName)
        {
            render.drawShadowText(notice.name, x + 5, 100, render.colColor(0x21), render.colColor(0x23));
        }
        render.drawShadowText(notice.label, x + 5, hasName ? 125 : 100, render.colColor(5), render.colColor(7));
        if (notice.amount)
        {
            render.drawEngShadowText(std::format("{:4d}", *notice.amount), x + width - 50, hasName ? 125 : 100, render.colColor(0x64), render.colColor(0x66));
        }
        if (!notice.detail.empty())
        {
            render.drawShadowText(notice.detail, x + 5, 150, render.colColor(0x64), render.colColor(0x66));
        }
    };
    auto noticeLayer = render.layer(noticePaint);
    render.updateAllScreen();
    menus.waitAnyKey();
    noticeLayer.hide();
    render.redraw();
}

int GuiSession::waitDialogueAdvance()
{

    while (true)
    {
        while (input.poll())
        {
            input.checkBasicEvent();
            if (input.event().type == SDL_EVENT_WINDOW_FOCUS_LOST)
            {
                input.resetDialogue();
            }
            if (input.event().type == SDL_EVENT_KEY_UP || input.event().type == SDL_EVENT_MOUSE_BUTTON_UP)
            {
                const bool confirm = (input.event().type == SDL_EVENT_KEY_UP &&
                    (input.event().key.key == SDLK_RETURN || input.event().key.key == SDLK_KP_ENTER || input.event().key.key == SDLK_SPACE)) ||
                    (input.event().type == SDL_EVENT_MOUSE_BUTTON_UP && input.event().button.button == SDL_BUTTON_LEFT);
                int key = input.event().key.key;
                if (input.event().type == SDL_EVENT_MOUSE_BUTTON_UP)
                {
                    key = 0;
                    if (input.event().button.button == SDL_BUTTON_LEFT)
                    {
                        key = SDLK_SPACE;
                        if (preferences.cellPhone == 1)
                        {
                            int x, y;
                            input.getMouseState(x, y);
                            if (x > preferences.centerX * 2 - 100 && y < 100)
                                key = SDLK_Y;
                        }
                    }
                    else if (input.event().button.button == SDL_BUTTON_RIGHT)
                        key = SDLK_ESCAPE;
                }
                if (input.dialogueRelease(confirm))
                    continue;
                return key;
            }
        }

        const bool* keys = SDL_GetKeyboardState(nullptr);
        const bool held = keys[SDL_SCANCODE_RETURN] || keys[SDL_SCANCODE_KP_ENTER] ||
            keys[SDL_SCANCODE_SPACE] || (SDL_GetMouseState(nullptr, nullptr) & SDL_BUTTON_LMASK);
        if (input.dialogueHeld(held, SDL_GetTicks()))
            return SDLK_RETURN;
        SDL_Delay(20);
    }
}

void GuiSession::playDialogue(const std::string& talkstr, int headnum, int dismode)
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
        heady = preferences.centerY * 2 - 75;
        diagx = 10;
        diagy = preferences.centerY * 2 - 130;
        break;
    case 2:
        headx = -1;
        heady = -1;
        diagx = 100;
        diagy = 30;
        break;
    case 5:
        headx = 40;
        heady = preferences.centerY * 2 - 75;
        diagx = 100;
        diagy = preferences.centerY * 2 - 130;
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
        diagy = preferences.centerY * 2 - 130;
        break;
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

    size_t pageStart = 0, visibleLines = 0;
    auto dialogueLayer = render.layer([&]
        {
            render.drawRectangleWithoutFrame(render.surfaces().screen, 0, diagy - 10, preferences.centerX * 2, 120, 0, 60);
            if (headx > 0)
            {
                render.drawHeadPic(headnum, headx, heady);
            }
            for (size_t row = 0; row < visibleLines; ++row)
            {
                render.drawShadowText(lines[pageStart + row], diagx + 20, diagy + int(row) * 22, render.colColor(255), render.colColor(0));
            }
        });
    int li = 0;
    for (size_t i = 0; i < lines.size(); i++)
    {
        li++;
        visibleLines = li;
        if (li >= 4 && i < lines.size() - 1)
        {
            render.updateAllScreen();
            int key;
            do
            {
                key = waitDialogueAdvance();
            } while (key == SDLK_LEFT || key == SDLK_RIGHT || key == SDLK_UP || key == SDLK_DOWN);
            li = 0;
            pageStart = i + 1;
            visibleLines = 0;
        }
    }
    render.updateAllScreen();
    int key;
    do
    {
        key = waitDialogueAdvance();
    } while (key == SDLK_LEFT || key == SDLK_RIGHT || key == SDLK_UP || key == SDLK_DOWN);
    render.redraw();
}

int GuiSession::enterNumber(int minValue, int maxValue, int x, int y, int initialValue)
{
    input.cleanKeyValue();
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

    auto strv = std::format("{}~{}", minValue, maxValue);

    int menu = -1;
    int sure = 0;    // 1=键盘, 2=鼠标
    int previousValue = -1;
    int previousMenu = -1;
    auto numberLayer = render.layer([&]
        {
            render.drawRectangle(render.surfaces().screen, x, y, 180, 180, 0, render.colColor(255), 50);
            render.drawRectangle(render.surfaces().screen, x + 20, y + 10, 140, 23, 0, render.colColor(255), 75);
            render.drawTextWithRectNoUpdate(strv, x, y - 35, drawLength(strv) * 10 + 7, render.colColor(0x21), render.colColor(0x27));
            render.drawShadowText(std::format("{:6d}", value), x + 80, y + 10, render.colColor(0x64), render.colColor(0x66));
            for (int i = 0; i <= lastButton; ++i)
            {
                render.drawRectangle(render.surfaces().screen, buttons[i].x, buttons[i].y, buttons[i].w, buttons[i].h, 0, render.colColor(i == menu ? 0x64 : 255), 50);
                render.drawShadowText(str[i], buttons[i].x + 8, buttons[i].y + buttons[i].h / 2 - 11, render.colColor(5), render.colColor(7));
            }
        });
    render.updateAllScreen();

    while (input.poll() || true)
    {
        input.checkBasicEvent();
        switch (input.event().type)
        {
        case SDL_EVENT_KEY_UP:
            if (input.event().key.key >= SDLK_0 && input.event().key.key <= SDLK_9)
            {
                menu = input.event().key.key - SDLK_0;
            }
            else if (input.event().key.key >= SDLK_KP_1 && input.event().key.key <= SDLK_KP_9)
            {
                menu = input.event().key.key - SDLK_KP_1 + 1;
            }
            else if (input.event().key.key == SDLK_KP_0)
            {
                menu = 0;
            }
            else if (input.event().key.key == SDLK_MINUS || input.event().key.key == SDLK_KP_MINUS)
            {
                menu = 10;
            }
            else if (input.event().key.key == SDLK_DELETE || input.event().key.key == SDLK_BACKSPACE)
            {
                menu = 11;
            }
            else if (input.event().key.key == SDLK_RETURN || input.event().key.key == SDLK_SPACE || input.event().key.key == SDLK_KP_ENTER)
            {
                menu = lastButton;
            }
            sure = 1;
            break;
        case SDL_EVENT_MOUSE_MOTION:
            menu = -1;
            for (int i = 0; i <= lastButton; i++)
            {
                if (input.mouseInRegion(buttons[i].x, buttons[i].y, buttons[i].w, buttons[i].h))
                {
                    menu = i;
                    break;
                }
            }
            break;
        case SDL_EVENT_MOUSE_BUTTON_UP:
            if (input.event().button.button == SDL_BUTTON_LEFT)
            {
                menu = -1;
                for (int i = 0; i <= lastButton; i++)
                {
                    if (input.mouseInRegion(buttons[i].x, buttons[i].y, buttons[i].w, buttons[i].h))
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
            render.updateAllScreen();
            previousValue = value;
            previousMenu = menu;
        }
        input.cleanKeyValue();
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
    numberLayer.hide();
    int result = regionParameter(value, minValue, maxValue);
    if (result != value)
    {
        render.redraw();
        render.updateAllScreen();
        auto msg = std::format("依據範圍自動調整為{}！", result);
        auto noticeLayer = render.layer([&]
            {
                render.drawTextWithRectNoUpdate(msg, x, y, drawLength(msg) * 10 + 7, render.colColor(0x64), render.colColor(0x66));
            });
        render.updateAllScreen();
        menus.waitAnyKey();
    }
    input.cleanKeyValue();
    return result;
}

void GuiSession::playEnding(const EndingEvent& ending)
{
    render.redraw();
    std::string str = ending.text;
    if (str.empty())
    {
        return;
    }
    int len = (int)str.size();
    int x = 30, y = 80;
    std::vector<std::string> visible;
    auto endingLayer = render.layer([&]
        {
            render.drawRectangleWithoutFrame(render.surfaces().screen, 0, 0, render.screenWidth(), render.screenHeight(), 0, 60);
            for (size_t row = 0; row < visible.size(); ++row)
            {
                render.drawShadowText(visible[row], x, 80 + int(row) * 25, render.colColor(255), render.colColor(255));
            }
        });
    std::string line;
    for (int i = 0; i <= len; i++)
    {
        if (i == len || str[i] == '\r')
        {
            if (!line.empty())
            {
                visible.push_back(line);
                render.updateAllScreen();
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
            menus.waitAnyKey();
            visible.clear();
            y = 80;
        }
        else if (str[i] != '\n')
        {
            line += str[i];
        }
    }
    menus.waitAnyKey();
}

void GuiSession::playExtendedDialogue(const ExtendedDialogueEvent& dialogue)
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
    maxCol = (int)((preferences.centerX * 2 - (768 - maxCol * colSpacing)) / colSpacing);

    int frameX = 50;
    int frameY = preferences.centerY * 2 - 180;
    int talkX = frameX + 50;
    int talkY = frameY + 35;
    int talkW = maxCol;
    int talkH = maxRow;
    int nameX = talkX;
    int nameY = frameY + 7;
    int headX = 30, Head_Y = preferences.centerY * 2 - 120;

    if (place > 2)
    {
        place = 5 - place;
    }
    if (place == 0)
    {
        headX = 30;
        Head_Y = preferences.centerY * 2 - 120;
    }
    else if (place == 1)
    {
        headX = preferences.centerX * 2 - 200;
        Head_Y = preferences.centerY * 2 - 120;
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

    struct TextRun
    {
        std::string text;
        int x, y;
        uint32_t foreground, background;
    };
    std::vector<TextRun> visibleText;
    auto dialogueLayer = render.layer([&]
        {
            render.drawRectangleWithoutFrame(render.surfaces().screen, 0, frameY, preferences.centerX * 2, 170, 0, 40);
            if (showhead == 0 && headnum >= 0)
            {
                render.drawHeadPic(headnum, headX, Head_Y);
            }
            if (!nameStr.empty() || showhead != 0)
            {
                render.drawShadowText(nameStr, nameX, nameY, render.colColor(5), render.colColor(7));
            }
            for (const auto& run : visibleText)
            {
                render.drawShadowText(run.text, run.x, run.y, run.foreground, run.background);
            }
        });
    // 显示对话
    render.redraw();
    uint32_t drawForeGroundCol = render.colColor(foreGroundCol);
    uint32_t drawBackGroundCol = render.colColor(backGroundCol);
    int len = (int)talkStr.size();
    int i = 0;    // 0-based index in C++
    input.cleanKeyValue();
    while (true)
    {
        visibleText.clear();
        render.updateAllScreen();

        int ix = 0, iy = 0;
        bool skipSync = false;
        while (input.poll() || true)
        {
            input.checkBasicEvent();
            // ESC / 右键 - 跳过
            if ((input.event().type == SDL_EVENT_KEY_UP && input.event().key.key == SDLK_ESCAPE) || (input.event().type == SDL_EVENT_MOUSE_BUTTON_UP && input.event().button.button == SDL_BUTTON_RIGHT))
            {
                skipSync = true;
                preferences.skipTalk = 1;
                break;
            }
            // Enter/Space/左键 - 加速
            if ((input.event().type == SDL_EVENT_KEY_UP && (input.event().key.key == SDLK_RETURN || input.event().key.key == SDLK_SPACE)) || (input.event().type == SDL_EVENT_MOUSE_BUTTON_UP && input.event().button.button == SDL_BUTTON_LEFT))
            {
                skipSync = true;
                preferences.skipTalk = 0;
            }
            if (!(ix < talkW && iy < talkH && i < len))
            {
                break;
            }

            // 检查@@等待按键
            if (i + 1 < len && talkStr.substr(i, 2) == waitAnyKeyCode)
            {
                i += 2;
                waitDialogueAdvance();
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
                        waitDialogueAdvance();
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
                    drawBackGroundCol = render.colColor(0x6F);
                    switch (i2)
                    {
                    case 0: drawForeGroundCol = render.colColor(0x63); break;
                    case 1: drawForeGroundCol = render.colColor(0x05); break;
                    case 2: drawForeGroundCol = render.colColor(0x13); break;
                    case 3: drawForeGroundCol = render.colColor(0x93); break;
                    case 4: drawForeGroundCol = render.colColor(0x32); break;
                    case 5: drawForeGroundCol = render.colColor(0x22); break;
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
                drawBackGroundCol = render.colColor(backGroundCol);
                drawForeGroundCol = render.colColor(foreGroundCol);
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
                visibleText.push_back({ tempstr, xtemp, talkY + rowSpacing * iy, drawForeGroundCol, drawBackGroundCol });
                i += len_utf8;
            }
            if (!skipSync && preferences.skipTalk == 0)
            {
                SDL_Delay(5);
                render.updateAllScreen();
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
                        render.updateAllScreen();
                        if (preferences.skipTalk == 0)
                        {
                            waitDialogueAdvance();
                            if (skipSync)
                            {
                                waitDialogueAdvance();
                            }
                            skipSync = false;
                        }
                    }
                    render.updateAllScreen();
                    break;
                }
            }
        }
        if (i >= len)
        {
            break;
        }
    }
    render.updateAllScreen();
    if (preferences.skipTalk == 0)
    {
        waitDialogueAdvance();
        if (false)
        {
            waitDialogueAdvance();    // skipSync is local, already handled
        }
    }
}

} // namespace kysppc
