#include "kys_gui_resources.h"
#include "kys_gui_context.h"
#include "kys_frontend.h"
// kys_engine.cpp - 基础引擎实现
// 对应 kys_engine.pas

#include "PotConv.h"
#include "SimpleCC.h"
#include "filefunc.h"
#include "kys_draw.h"
#include "kys_text.h"
#include "kys_content_io.h"
#include "kys_audio.h"
#include "kys_engine_draw.h"
#include "kys_gui_utils.h"
#include "kys_main.h"
#include "kys_presenter.h"

#include <SDL3/SDL.h>
#include <SDL3_mixer/SDL_mixer.h>
#include <SDL3_ttf/SDL_ttf.h>
#ifdef __EMSCRIPTEN__
#include "kys_web.h"
#include <SDL3_image/SDL_image.h>
#include <emscripten.h>
#endif

#include <algorithm>
#include <cmath>
#include <numbers>
#include <cstdarg>
#include <cstdio>
#include <cstring>
#include <format>
#include <map>
#include <string>
#include <vector>

namespace kysppc
{

// ---- 屏幕管理 ----

UiTask<void> GuiInput::confirmQuit()
{
    if (!quitRequested) co_return;
    quitRequested = false;
    pendingInput.clear();
    if (quitHandler) co_await quitHandler();
    event_ = {};
}

UiTask<bool> GuiInput::nextEvent(std::chrono::milliseconds timeout)
{
    co_await confirmQuit();
    for (;;)
    {
        std::optional<UiLoop::Event> event;
        if (!pendingInput.empty())
        {
            event = std::move(pendingInput.front());
            pendingInput.pop_front();
        }
        else event = co_await ui.nextEvent(timeout);
        if (quitRequested)
        {
            co_await confirmQuit();
            continue;
        }
        if (!event) { event_ = {}; co_return false; }
        event_ = event->value;
        inputText = std::move(event->text);
        if (event_.type == SDL_EVENT_TEXT_INPUT) event_.text.text = inputText.c_str();
        co_return true;
    }
}

UiTask<std::optional<UiAction>> GuiInput::nextAction(UiBindings bindings, std::chrono::milliseconds timeout)
{
    const bool timed = timeout != std::chrono::milliseconds::max();
    const auto end = timed ? std::chrono::steady_clock::now() + timeout : std::chrono::steady_clock::time_point::max();
    for (;;)
    {
        const auto remaining = timed ? std::max(std::chrono::milliseconds::zero(),
            std::chrono::duration_cast<std::chrono::milliseconds>(end - std::chrono::steady_clock::now())) : timeout;
        if (!co_await nextEvent(remaining)) co_return std::nullopt;
        auto translated = action(bindings);
        if (translated.kind != UiActionKind::None) co_return translated;
        if (timed && timeout > std::chrono::milliseconds::zero() && std::chrono::steady_clock::now() >= end)
            co_return std::nullopt;
        // Ignored input does not end a poll, nor extend a timed wait. A zero
        // timeout still drains already queued events through the shared pump.
    }
}

UiAction GuiInput::action(UiBindings bindings) const
{
    return translateUiAction(event_, bindings, float(render.screenWidth()) / preferences.resolutionX,
        float(render.screenHeight()) / preferences.resolutionY);
}

std::optional<SDL_Keycode> GuiInput::releasedKey() const
{
    if (event_.type == SDL_EVENT_KEY_UP) return event_.key.key;
    if (event_.type != SDL_EVENT_MOUSE_BUTTON_UP) return std::nullopt;
    if (event_.button.button == SDL_BUTTON_RIGHT) return SDLK_ESCAPE;
    if (event_.button.button != SDL_BUTTON_LEFT) return SDL_Keycode{0};
    const auto point = action();
    if (preferences.cellPhone == 1 && point.x > preferences.centerX * 2 - 100 && point.y < 100)
        return SDLK_Y;
    return SDLK_SPACE;
}

bool GuiInput::confirmationHeld() const
{
    const bool* keys = SDL_GetKeyboardState(nullptr);
    return keys[SDL_SCANCODE_RETURN] || keys[SDL_SCANCODE_KP_ENTER] || keys[SDL_SCANCODE_SPACE] ||
        (SDL_GetMouseState(nullptr, nullptr) & SDL_BUTTON_LMASK);
}

UiTask<void> GuiInput::delay(std::chrono::milliseconds duration)
{
    // A presentation step is visible for at least one frame, including steps
    // whose historical delay was zero or shorter than the frame cadence.
    const auto end = std::chrono::steady_clock::now() + duration;
    co_await ui.nextFrame();
    do
    {
        co_await confirmQuit();
        const auto remaining = std::chrono::duration_cast<std::chrono::milliseconds>(end - std::chrono::steady_clock::now());
        if (remaining <= std::chrono::milliseconds::zero()) break;
        co_await ui.delay(std::min(remaining, std::chrono::milliseconds(16)));
    } while (true);
}

UiTask<void> GuiInput::waitForInput(std::chrono::milliseconds duration)
{
    const auto end = std::chrono::steady_clock::now() + duration;
    do
    {
        co_await confirmQuit();
        const auto remaining = std::chrono::duration_cast<std::chrono::milliseconds>(end - std::chrono::steady_clock::now());
        if (remaining <= std::chrono::milliseconds::zero()) break;
        auto event = co_await ui.nextEvent(remaining);
        if (quitRequested) co_await confirmQuit();
        else if (event && pendingInput.size() < 128) pendingInput.push_back(std::move(*event));
    } while (true);
    // Even a zero-speed setting must yield to SDL and sibling operations.
    co_await ui.delay(std::chrono::milliseconds(0));
}

void GuiRenderer::applyRenderScale()
{
    gui->presenter.setScaleMode(preferences.smooth == 0 ? SDL_SCALEMODE_NEAREST : SDL_SCALEMODE_LINEAR);
}

void GuiRenderer::presentFrame()
{
    if (display.painting || !gui->renderer || !gui->surfaces().screen)
    {
        return;
    }
#ifdef __EMSCRIPTEN__
    audio.poll();
#endif
    if (!display.frameRequested) return;
    display.frameRequested = false;
    repaint();
    if (!gui->presenter.present(gui->renderer))
    {
        return;
    }
    SDL_RenderPresent(gui->renderer);
#ifdef __EMSCRIPTEN__
    EM_ASM({ Module.gamePresented(); });
#endif
}

void GuiRenderer::transBlackScreen()
{

    drawRectangleWithoutFrame(gui->surfaces().screen, 0, 0, preferences.centerX * 2, preferences.centerY * 2, 0, 50);
}

void GuiRenderer::resizeWindow(int w, int h)
{
    auto& gui = *this->gui;
    preferences.resolutionX = w;
    preferences.resolutionY = h;
}

void GuiRenderer::switchFullscreen()
{
    if (!gui->window)
    {
        return;
    }
    bool targetFullscreen = (preferences.fullscreen == 0);
    SDL_SetWindowFullscreen(gui->window, targetFullscreen);

    uint64_t flags = SDL_GetWindowFlags(gui->window);
    preferences.fullscreen = (flags & SDL_WINDOW_FULLSCREEN) ? 1 : 0;
    SDL_GetWindowSize(gui->window, &preferences.resolutionX, &preferences.resolutionY);
    requestFrame();
}

void GuiInput::getMouseState(int& x, int& y)
{
    float fx, fy;
    SDL_GetMouseState(&fx, &fy);
    x = (int)(fx * render.screenWidth() / preferences.resolutionX + 0.5f);
    y = (int)(fy * render.screenHeight() / preferences.resolutionY + 0.5f);
}

void GuiInput::getMousePosition(int& x, int& y, int x0, int y0, int yp)
{
    float px, py;
    SDL_GetMouseState(&px, &py);
    getMapPositionFromScreen(x, y, px, py, x0, y0, yp);
}

void GuiInput::getMapPositionFromScreen(int& x, int& y, float px, float py, int x0, int y0, int yp)
{
    getMapPositionFromPoint(x, y, px * render.screenWidth() / preferences.resolutionX,
        py * render.screenHeight() / preferences.resolutionY, x0, y0, yp);
}

void GuiInput::getMapPositionFromPoint(int& x, int& y, float px, float py, int x0, int y0, int yp)
{
    int x1 = (int)(px + 0.5f);
    int y1 = (int)(py + 0.5f);
    x = (-x1 + preferences.centerX + 2 * (y1 + yp) - 2 * preferences.centerY + 18) / 36 + x0;
    y = (x1 - preferences.centerX + 2 * (y1 + yp) - 2 * preferences.centerY + 18) / 36 + y0;
}

bool GuiInput::movementHeld() const
{
    const bool* keys = SDL_GetKeyboardState(nullptr);
    return keys[SDL_SCANCODE_LEFT] || keys[SDL_SCANCODE_RIGHT] || keys[SDL_SCANCODE_UP] || keys[SDL_SCANCODE_DOWN];
}

bool GuiInput::mouseInRegion(int x, int y, int w, int h)
{
    int mx, my;
    getMouseState(mx, my);
    return mx >= x && mx < x + w && my >= y && my < y + h;
}

bool GuiInput::mouseInRegion(int x, int y, int w, int h, int& x1, int& y1)
{
    getMouseState(x1, y1);
    return x1 >= x && x1 < x + w && y1 >= y && y1 < y + h;
}

void GuiInput::cleanKeyValue()
{
    event_.key.key = 0;
    event_.button.button = 0;
}

// ---- 事件处理 ----

bool GuiInput::inReturn(int x, int y)
{
    return inRegion(x, y, preferences.virtualAx, preferences.virtualAy, 100, 100);
}

bool GuiInput::inEscape(int x, int y)
{
    return inRegion(x, y, preferences.virtualBx, preferences.virtualBy, 100, 100);
}

uint32_t GuiInput::inVirtualKey(int x, int y, uint32_t& key)
{
    int crossX = preferences.virtualCrossX;
    int crossY = preferences.virtualCrossY;
    int keySize = preferences.virtualKeySize;

    uint32_t result = 0;

    // Tab区域1: 右下角 200x200（与Pascal版一致）
    if (inRegion(x, y, preferences.centerX * 2 - 200, preferences.centerY * 2 - 200, 200, 200))
    {
        result = SDLK_TAB;
    }
    // Tab区域2: 十字键左侧+下方大区域
    if (inRegion(x, y, 0, crossY, keySize * 2 + crossX, preferences.centerY * 2 - crossY))
    {
        result = SDLK_TAB;
    }
    // Up button
    if (inRegion(x, y, crossX, crossY, keySize, keySize))
    {
        result = SDLK_UP;
    }
    // Left button
    if (inRegion(x, y, crossX - keySize, crossY + keySize, keySize, keySize))
    {
        result = SDLK_LEFT;
    }
    // Down button
    if (inRegion(x, y, crossX, crossY + keySize * 2, keySize, keySize))
    {
        result = SDLK_DOWN;
    }
    // Right button
    if (inRegion(x, y, crossX + keySize, crossY + keySize, keySize, keySize))
    {
        result = SDLK_RIGHT;
    }

    key = result;
    return result;
}

bool GuiInput::eventFilter(void* p, SDL_Event* event)
{
    return static_cast<GuiInput*>(p)->filter(event);
}
bool GuiInput::filter(SDL_Event* e)
{
    switch (e->type)
    {
    case SDL_EVENT_FINGER_UP:
    case SDL_EVENT_FINGER_DOWN:
    case SDL_EVENT_GAMEPAD_AXIS_MOTION:
    case SDL_EVENT_GAMEPAD_BUTTON_DOWN:
    case SDL_EVENT_GAMEPAD_BUTTON_UP:
        return false;
    case SDL_EVENT_FINGER_MOTION:
        if (preferences.cellPhone == 0)
        {
            return false;
        }
        return true;
    case SDL_EVENT_DID_ENTER_FOREGROUND:
        audio.playMusic(audio.currentMusic(), -1, 0);
        return true;
    case SDL_EVENT_DID_ENTER_BACKGROUND:
        audio.stopMusic();
        return true;
    }
    return true;
}

uint32_t GuiInput::checkBasicEvent()
{

    // 刷掉无用事件
    SDL_FlushEvent(SDL_EVENT_MOUSE_WHEEL);
    SDL_FlushEvent(SDL_EVENT_JOYSTICK_AXIS_MOTION);
    SDL_FlushEvent(SDL_EVENT_FINGER_MOTION);
    if (preferences.cellPhone == 1)
    {
        SDL_FlushEvent(SDL_EVENT_MOUSE_MOTION);
    }

    /*
    if (CellPhone == 1 && ShowVirtualKey != 0)
    {
        int mx, my;
        SDL_GetMouseState2(mx, my);
        inVirtualKey(mx, my, VirtualKeyValue);
    }
    else
    {
        VirtualKeyValue = 0;
    }*/

    // 检测ESC键抬起，设置全局标志（防止自动战斗动画消耗事件后被后续事件覆盖）
    if (event_.type == SDL_EVENT_KEY_UP && event_.key.key == SDLK_ESCAPE)
    {
        battleAutoEscapePressed = true;
    }

    uint32_t result = event_.type;
    switch (event_.type)
    {
    case SDL_EVENT_JOYSTICK_BUTTON_UP:
        event_.type = SDL_EVENT_KEY_UP;
        if (event_.jbutton.button == joyEscape)
        {
            event_.key.key = SDLK_ESCAPE;
        }
        else if (event_.jbutton.button == joyReturn)
        {
            event_.key.key = SDLK_RETURN;
        }
        else if (event_.jbutton.button == joyUp)
        {
            event_.key.key = SDLK_UP;
        }
        else if (event_.jbutton.button == joyDown)
        {
            event_.key.key = SDLK_DOWN;
        }
        else if (event_.jbutton.button == joyLeft)
        {
            event_.key.key = SDLK_LEFT;
        }
        else if (event_.jbutton.button == joyRight)
        {
            event_.key.key = SDLK_RIGHT;
        }
        break;
    case SDL_EVENT_JOYSTICK_BUTTON_DOWN:
        event_.type = SDL_EVENT_KEY_DOWN;
        if (event_.jbutton.button == joyUp)
        {
            event_.key.key = SDLK_UP;
        }
        else if (event_.jbutton.button == joyDown)
        {
            event_.key.key = SDLK_DOWN;
        }
        else if (event_.jbutton.button == joyLeft)
        {
            event_.key.key = SDLK_LEFT;
        }
        else if (event_.jbutton.button == joyRight)
        {
            event_.key.key = SDLK_RIGHT;
        }
        break;
    case SDL_EVENT_QUIT:
        quitRequested = true;
        break;
    case SDL_EVENT_WINDOW_RESIZED:
        render.resizeWindow(event_.window.data1, event_.window.data2);
        render.requestFrame();
        break;
    case SDL_EVENT_DID_ENTER_FOREGROUND:
        audio.playMusic(audio.currentMusic(), -1, 0);
        break;
    case SDL_EVENT_DID_ENTER_BACKGROUND:
        audio.stopMusic(0);
        break;
    case SDL_EVENT_FINGER_MOTION:
        /*if (CellPhone == 1)
        {
            if (event.tfinger.fingerID == 1)
            {
                uint32_t msCount = SDL_GetTicks() - FingerTick;
                uint32_t msWait = 50;
                if (BattleSelecting)
                {
                    msWait = 100;
                }
                if (msCount > 500)
                {
                    FingerCount = 1;
                }
                if ((FingerCount <= 2 && msCount > 200) || (FingerCount > 2 && msCount > msWait))
                {
                    FingerCount++;
                    FingerTick = SDL_GetTicks();
                    event.type = SDL_EVENT_KEY_DOWN;
                    event.key.key = AngleToDirection(event.tfinger.dy, event.tfinger.dx);
                }
            }
        }*/
        break;
    case SDL_EVENT_MOUSE_MOTION:
        /*if (CellPhone == 1)
        {
            FingerCount = 0;
            int mx, my;
            SDL_GetMouseState2(mx, my);
            if (inEscape(mx, my))
            {
                event.type = 0;
            }
            if (inReturn(mx, my))
            {
                event.type = 0;
            }
            inVirtualKey(mx, my, VirtualKeyValue);
        }*/
        break;
    case SDL_EVENT_MOUSE_BUTTON_DOWN:
        /*if (CellPhone == 1 && ShowVirtualKey != 0)
        {
            int mx, my;
            SDL_GetMouseState2(mx, my);
            inVirtualKey(mx, my, VirtualKeyValue);
            if (VirtualKeyValue != 0)
            {
                event.type = SDL_EVENT_KEY_DOWN;
                event.key.key = VirtualKeyValue;
            }
        }*/
        break;    // 必须break，避免fallthrough到KEY_UP/MOUSE_BUTTON_UP
    case SDL_EVENT_KEY_UP:
    case SDL_EVENT_MOUSE_BUTTON_UP:
        /*if (CellPhone == 1 && event.type == SDL_EVENT_MOUSE_BUTTON_UP && event.button.button == SDL_BUTTON_LEFT)
        {
            int mx, my;
            SDL_GetMouseState2(mx, my);
            inVirtualKey(mx, my, VirtualKeyValue);
            if (inEscape(mx, my))
            {
                event.button.button = SDL_BUTTON_RIGHT;
                event.key.key = SDLK_ESCAPE;
                BattleAutoEscapePressed = true;
                kyslog("Change to escape");
            }
            else if (inReturn(mx, my))
            {
                event.type = SDL_EVENT_KEY_UP;
                event.key.key = SDLK_RETURN;
                kyslog("Change to return");
            }
            else if (ShowVirtualKey != 0 && VirtualKeyValue != 0)
            {
                event.type = SDL_EVENT_KEY_UP;
                event.key.key = VirtualKeyValue;
            }
            else if (Where == 2 && BattleSelecting)
            {
                event.button.button = 0;
            }
            if (FingerCount >= 1)
            {
                event.button.button = 0;
            }
        }*/
        if (event_.key.key == SDLK_KP_ENTER)
        {
            event_.key.key = SDLK_RETURN;
        }
        break;
    }
    return result;
}

UiTask<void> GuiMenus::quitConfirm()
{
    if (preferences.exitGame == 0 || askingQuit)
    {
        requestQuit();
        co_return;
    }
    if (askingQuit)
    {
        co_return;
    }
    askingQuit = true;
    auto dimmer = render.layer([&]
        {
            render.drawRectangleWithoutFrame(render.surfaces().screen, 0, 0, render.screenWidth(), render.screenHeight(), 0, 50);
        });
    std::string menuStr[2] = { "取消", "確認" };
    if (co_await commonMenu(preferences.centerX * 2 - 50, 2, 45, menuStr) == 1)
    {
        requestQuit();
    }
    dimmer.hide();
    render.requestFrame();

    askingQuit = false;
    co_return;
}

int GuiInput::angleToDirection(double y, double x)
{
    // 与Pascal版一致: arctan2(-y, x)，方向区域各占PI/2
    double angle = atan2(-y, x);
    const double angleregion = std::numbers::pi / 4;
    int result = 0;
    if (fabs(angle + std::numbers::pi / 8) < angleregion)
    {
        result = SDLK_RIGHT;
    }
    if (fabs(angle - std::numbers::pi * 3 / 8) < angleregion)
    {
        result = SDLK_UP;
    }
    if (fabs(angle - std::numbers::pi * 7 / 8) < angleregion || angle < -std::numbers::pi * 7 / 8)
    {
        result = SDLK_LEFT;
    }
    if (fabs(angle + std::numbers::pi * 5 / 8) < angleregion)
    {
        result = SDLK_DOWN;
    }
    if (preferences.screenRotate == 1)
    {
        if (result == SDLK_UP)
        {
            result = SDLK_LEFT;
        }
        else if (result == SDLK_DOWN)
        {
            result = SDLK_RIGHT;
        }
        else if (result == SDLK_LEFT)
        {
            result = SDLK_DOWN;
        }
        else if (result == SDLK_RIGHT)
        {
            result = SDLK_UP;
        }
    }
    return result;
}

GuiInput::~GuiInput()
{
    if (watching) SDL_RemoveEventWatch(eventFilter, this);
}
void GuiInput::watchEvents()
{
    if (watching) SDL_RemoveEventWatch(eventFilter, this);
    watching = false;
    if (!SDL_AddEventWatch(eventFilter, this)) throw std::runtime_error(SDL_GetError());
    watching = true;
}

} // namespace kysppc
