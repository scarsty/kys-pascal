#include "kys_gui_resources.h"
#include "kys_battle_gui.h"
#include "kys_queries.h"
#include "kys_gui_context.h"
#include "kys_content_io.h"
#include "kys_frontend.h"
#include "kys_presenter.h"

#include "INIReader.h"
#include "filefunc.h"
#include "kys_draw.h"
#include "kys_audio.h"
#include "kys_engine_draw.h"
#include "kys_gui_exploration.h"
#include "kys_gui_travel.h"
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
#ifndef NOMINMAX
#define NOMINMAX
#endif
#include <windows.h>
#endif

namespace kysppc
{

static int signof(int x)
{
    return (x > 0) ? 1 : (x < 0) ? -1 :
                                   0;
}

UiTask<StepResult> GuiExplorationInput::stepGuiGame(int direction, StepMode mode)
{
    const int x = view.state.control.location == 0 ? view.state.exploration.worldX : view.state.exploration.sceneX;
    const int y = view.state.control.location == 0 ? view.state.exploration.worldY : view.state.exploration.sceneY;
    const int scene = view.state.exploration.currentScene, where = view.state.control.location;
    const auto outcome = owner.beginAction(StepAction{direction, mode});
    StepResult result{view.state.control.location == 0 ? (x != view.state.exploration.worldX || y != view.state.exploration.worldY) : (x != view.state.exploration.sceneX || y != view.state.exploration.sceneY),
        hasAutomaticWork(view.state) || needsGameInput(view.state), where != view.state.control.location || scene != view.state.exploration.currentScene, outcome};
    animation.sceneIdle = false;
    if (result.outcome.accepted) co_await session.driveGuiGameOperation();
    result.transition = result.transition || where != view.state.control.location || scene != view.state.exploration.currentScene;
    co_await session.playGuiGameEvents();
    co_return result;
}
UiTask<InteractionReport> GuiExplorationInput::interactGuiGame()
{
    auto result = owner.interact();
    if (result.outcome.accepted) co_await session.driveGuiGameOperation();
    co_await session.playGuiGameEvents();
    co_return result;
}
// ---- 等待按键 ----

UiTask<int> GuiMenus::waitAnyKey()
{
    co_return co_await key();
}

UiTask<int> GuiMenus::key()
{
    input.cleanKeyValue();
    while (co_await input.nextEvent())
    {
        if (auto key = input.releasedKey())
        {
            input.cleanKeyValue();
            co_return *key;
        }
    }
    co_return 0;
}

// ---- 行走（严格按Pascal版: 连续按键+速度加速+动画+鼠标寻路） ----

void GuiExplorationInput::drawCursor()
{
    if (hasAutomaticWork(view.state) || needsGameInput(view.state)) return;
    const bool world = view.state.control.location == 0;
    const int x = world ? view.state.exploration.worldX : view.state.exploration.sceneX;
    const int y = world ? view.state.exploration.worldY : view.state.exploration.sceneY;
    int tileX, tileY;
    const auto scene = view.state.exploration.currentScene;
    const int height = world ? 0 : view.state.campaign.sceneTiles[scene][4][x][y];
    input.getMousePosition(tileX, tileY, x, y, height);
    if (!world && (tileX < 0 || tileX >= 64 || tileY < 0 || tileY >= 64)) return;
    const auto position = render.getPositionOnScreen(tileX, tileY, x, y);
    const int tileHeight = world ? 0 : view.state.campaign.sceneTiles[scene][4][tileX][tileY];
    render.drawMPic(1, position.x, position.y - tileHeight, 0, 50, 0, 0);
}

UiTask<void> GuiExplorationInput::walk()
{
    if (view.state.control.location >= 3)
    {
        co_return;
    }

    uint32_t next_time = SDL_GetTicks();

    int walking = 0;
    int speed = 0;
    int gotoEntrance = -1;
    render.requestFrame();
    animation.mainMapStill = 0;
    animation.mainMapStillCount = 0;
    auto cursorLayer = render.layer([&] {
        if (view.state.control.location == 0 && walking == 0 && preferences.worldAnimationEnabled > 0)
            drawCursor();
    });

    const UiBindings controls{.navigation = UiNavigation::Movement,
        .enter = UiActionKind::Interact, .space = UiActionKind::Interact,
        .primary = UiActionKind::Point, .middle = UiActionKind::Interact};

    while (true)
    {
        if (view.state.control.location >= 3)
        {
            break;
        }

        uint32_t now = SDL_GetTicks();

        // 每320ms步伐动画
        if ((int)(now - next_time) > 0 && view.state.control.location == 0)
        {
            if (walking == 0)
            {
                animation.mainMapStillCount++;
            }
            else
            {
                animation.mainMapStillCount = 0;
            }
            if (animation.mainMapStillCount >= 10)
            {
                animation.mainMapStill = 1;
                animation.mainMapStep++;
                if (animation.mainMapStep > 6)
                {
                    animation.mainMapStep = 1;
                }
            }
            next_time = now + 320;
        }

        // Drain input before rendering; a quick press/release still takes one step.
        bool releaseAfterStep = false;
        while (auto action = co_await input.nextAction(controls, std::chrono::milliseconds(0)))
        {
            switch (action->kind)
            {
            case UiActionKind::Navigate:
                owner.beginAction(FaceAction{action->dx < 0 ? 2 : action->dx > 0 ? 1 : action->dy < 0 ? 0 : 3});
                walking = 1;
                releaseAfterStep = false;
                break;
            case UiActionKind::StopMoving:
                if (walking == 1 && !input.movementHeld())
                {
                    if (speed == 0) releaseAfterStep = true;
                    else { walking = 0; speed = 0; }
                }
                break;
            case UiActionKind::FocusLost:
                walking = 0;
                speed = 0;
                break;
            case UiActionKind::Cancel:
                co_await menus.menuEsc();
                navigation->currentStep = -1;
                walking = 0;
                speed = 0;
                break;
            case UiActionKind::PointerMove:
                if (preferences.showVirtualKey == 0)
                {
                    const int mx2 = int(action->x), my2 = int(action->y);
                    if (mx2 < preferences.centerX && my2 < preferences.centerY)
                    {
                        owner.beginAction(FaceAction{2});
                    }
                    if (mx2 > preferences.centerX && my2 < preferences.centerY)
                    {
                        owner.beginAction(FaceAction{0});
                    }
                    if (mx2 < preferences.centerX && my2 > preferences.centerY)
                    {
                        owner.beginAction(FaceAction{3});
                    }
                    if (mx2 > preferences.centerX && my2 > preferences.centerY)
                    {
                        owner.beginAction(FaceAction{1});
                    }
                }
                break;
            case UiActionKind::Point:
                if (preferences.touchWalk)
                {
                    walking = 2;
                    int axp, ayp;
                    input.getMapPositionFromPoint(axp, ayp, action->x, action->y, view.state.exploration.worldX, view.state.exploration.worldY);
                    if (ayp >= 0 && ayp <= 479 && axp >= 0 && axp <= 479)
                    {
                        memset(navigation->pathCost, 0xFF, sizeof(navigation->pathCost));
                        findWay(view.state.exploration.worldX, view.state.exploration.worldY);
                        gotoEntrance = -1;
                        if (view.content.buildY[axp][ayp] > 0 && view.derived.entrance[axp][ayp] < 0)
                        {
                            int bx = view.content.buildX[axp][ayp];
                            int by = view.content.buildY[axp][ayp];
                            axp = bx;
                            ayp = by;
                            auto setBuildingEntrance = [&]()
                            {
                                for (int i1 = bx - 3; i1 <= bx; i1++)
                                {
                                    for (int i2 = by - 3; i2 <= by; i2++)
                                    {
                                        if (i1 >= 0 && i2 >= 0 && view.derived.entrance[i1][i2] >= 0 && view.content.buildX[i1][i2] == bx && view.content.buildY[i1][i2] == by)
                                        {
                                            axp = i1;
                                            ayp = i2;
                                            return;
                                        }
                                    }
                                }
                            };
                            setBuildingEntrance();
                        }
                        if (view.derived.entrance[axp][ayp] >= 0)
                        {
                            int minstep = 4096;
                            for (int i = 0; i < 4; i++)
                            {
                                int axp1 = axp, ayp1 = ayp;
                                switch (i)
                                {
                                case 0: axp1 = axp - 1; break;
                                case 1: ayp1 = ayp + 1; break;
                                case 2: ayp1 = ayp - 1; break;
                                case 3: axp1 = axp + 1; break;
                                }
                                if (axp1 >= 0 && axp1 < 480 && ayp1 >= 0 && ayp1 < 480)
                                {
                                    int step = navigation->pathCost[axp1][ayp1];
                                    if (step >= 0 && minstep > step)
                                    {
                                        gotoEntrance = i;
                                        minstep = step;
                                    }
                                }
                            }
                            if (gotoEntrance >= 0)
                            {
                                switch (gotoEntrance)
                                {
                                case 0: axp = axp - 1; break;
                                case 1: ayp = ayp + 1; break;
                                case 2: ayp = ayp - 1; break;
                                case 3: axp = axp + 1; break;
                                }
                                gotoEntrance = 3 - gotoEntrance;
                            }
                        }
                        moveman(view.state.exploration.worldX, view.state.exploration.worldY, axp, ayp);
                        navigation->currentStep = navigation->pathCost[axp][ayp] - 1;
                    }
                    else
                    {
                        walking = 0;
                    }
                }
                break;
            default: break;
            }
        }

        // 行走处理
        if (walking > 0)
        {
            animation.mainMapStill = 0;
            animation.mainMapStillCount = 0;
            switch (walking)
            {
            case 1:
            {
                speed++;
                if (speed == 1 || speed >= 5)
                {
                    animation.mainMapStep++;
                    if (animation.mainMapStep >= 7)
                    {
                        animation.mainMapStep = 1;
                    }
                    co_await stepGuiGame(view.state.exploration.worldFacing);
                }
                break;
            }
            case 2:
            {
                if (navigation->currentStep < 0)
                {
                    walking = 0;
                    if (gotoEntrance >= 0)
                    {
                        co_await stepGuiGame(gotoEntrance);
                        co_await session.playGuiGameEvents();
                    }
                }
                else
                {
                    animation.mainMapStill = 0;
                    if (signof(navigation->pathX[navigation->currentStep] - view.state.exploration.worldX) < 0)
                    {
                        owner.beginAction(FaceAction{0});
                    }
                    else if (signof(navigation->pathX[navigation->currentStep] - view.state.exploration.worldX) > 0)
                    {
                        owner.beginAction(FaceAction{3});
                    }
                    else if (signof(navigation->pathY[navigation->currentStep] - view.state.exploration.worldY) > 0)
                    {
                        owner.beginAction(FaceAction{1});
                    }
                    else
                    {
                        owner.beginAction(FaceAction{2});
                    }
                    animation.mainMapStep++;
                    if (animation.mainMapStep >= 7)
                    {
                        animation.mainMapStep = 1;
                    }
                    if (abs(view.state.exploration.worldX - navigation->pathX[navigation->currentStep]) + abs(view.state.exploration.worldY - navigation->pathY[navigation->currentStep]) != 1 || !(co_await stepGuiGame(view.state.exploration.worldFacing, StepMode::Path)).moved)
                        walking = 0;
                    navigation->currentStep--;
                }
                break;
            }
            }
            render.requestFrame();
            if (view.state.control.location == 1)
            {
                walking = 0;
                animation.mainMapStep = 0;
                animation.mainMapStill = 0;
                animation.mainMapStillCount = 0;
                speed = 0;
                if (preferences.worldAnimationEnabled == 0)
                {
                    render.requestFrame();
                }
            }
        }

        // 进入场景后行走
        if (view.state.control.location == 1)
        {
            co_await walkInScene();
        }

        if (releaseAfterStep && walking == 1)
        {
            walking = 0;
            speed = 0;
        }

        input.setKey(0);
        input.setButton(0);

        if (walking == 0)
        {
            if (preferences.worldAnimationEnabled > 0)
            {
                render.requestFrame();
            }
            co_await input.waitForInput(std::chrono::milliseconds(40));
        }
        else
        {
            co_await input.waitForInput(std::chrono::milliseconds(preferences.walkSpeed));
        }
    }
    co_return;
}

// ---- 场景行走（严格按Pascal版: 连续按键+出口/跳转+NPC动画+鼠标寻路） ----

UiTask<bool> GuiSession::startNewGame()
{
    owner.beginAction(BeginNewGameAction{});
    co_await driveGuiGameOperation();
    co_return view.state.control.campaignStarted;
}

UiTask<int> GuiExplorationInput::walkInScene()
{
    uint32_t next_time = SDL_GetTicks();
    reset();
    int walking = 0;
    int amiCount = 0;
    int speed = 0;
    int localStillcount = 0;
    int gotoevent_local = -1;
    auto cursorLayer = render.layer([&] {
        if (view.state.control.location == 1 && walking == 0 && preferences.sceneAnimationMode > 0)
            drawCursor();
    });

    render.initialScene();
    render.requestFrame();
    co_await showSceneName(view.state.exploration.currentScene);

    const UiBindings controls{.navigation = UiNavigation::Movement,
        .enter = UiActionKind::Interact, .space = UiActionKind::Interact,
        .primary = UiActionKind::Point, .middle = UiActionKind::Interact};

    while (true)
    {
        if (view.state.control.location != 1)
        {
            break;
        }
        uint32_t now = SDL_GetTicks();
        // 每200ms NPC动画+换色
        if ((int)(now - next_time) > 0)
        {
            if (walking == 0)
            {
                localStillcount++;
            }
            else
            {
                localStillcount = 0;
            }
            if (localStillcount >= 20)
            {
                animation.sceneIdle = true;
                localStillcount = 0;
            }
            next_time = now + 200;
            amiCount++;
        }

        // Drain input before rendering; a quick press/release still takes one step.
        bool releaseAfterStep = false;
        while (auto action = co_await input.nextAction(controls, std::chrono::milliseconds(0)))
        {
            switch (action->kind)
            {
            case UiActionKind::Navigate:
                owner.beginAction(FaceAction{action->dx < 0 ? 2 : action->dx > 0 ? 1 : action->dy < 0 ? 0 : 3});
                walking = 1;
                releaseAfterStep = false;
                break;
            case UiActionKind::StopMoving:
                if (walking == 1 && !input.movementHeld())
                {
                    if (speed == 0) releaseAfterStep = true;
                    else { walking = 0; speed = 0; }
                }
                break;
            case UiActionKind::FocusLost:
                walking = 0;
                speed = 0;
                break;
            case UiActionKind::Cancel:
                co_await menus.menuEsc();
                navigation->currentStep = -1;
                walking = 0;
                speed = 0;
                if (view.state.control.location == 0)
                {
                    if (view.state.exploration.currentScene >= 0 && view.state.exploration.exitSceneMusicNum >= 0)
                    {
                        audio.stopMusic();
                        audio.playMusic(view.state.exploration.exitSceneMusicNum, -1);
                    }
                    render.requestFrame();
                    co_return 0;
                }
                break;
            case UiActionKind::Interact:
                co_await interactGuiGame();
                break;
            case UiActionKind::Point:
                if (preferences.touchWalk)
                {
                    if (walking == 0)
                    {
                        walking = 2;
                        int axp, ayp;
                        input.getMapPositionFromPoint(axp, ayp, action->x, action->y, view.state.exploration.sceneX, view.state.exploration.sceneY, view.state.campaign.sceneTiles[view.state.exploration.currentScene][4][view.state.exploration.sceneX][view.state.exploration.sceneY]);
                        if (ayp >= 0 && ayp <= 63 && axp >= 0 && axp <= 63)
                        {
                            memset(navigation->pathCost, 0xFF, sizeof(navigation->pathCost));
                            findWay(view.state.exploration.sceneX, view.state.exploration.sceneY);
                            gotoevent_local = -1;
                            if (view.state.campaign.sceneTiles[view.state.exploration.currentScene][3][axp][ayp] >= 0)
                            {
                                if (abs(axp - view.state.exploration.sceneX) + abs(ayp - view.state.exploration.sceneY) == 1)
                                {
                                    if (axp < view.state.exploration.sceneX)
                                    {
                                        owner.beginAction(FaceAction{0});
                                    }
                                    if (axp > view.state.exploration.sceneX)
                                    {
                                        owner.beginAction(FaceAction{3});
                                    }
                                    if (ayp < view.state.exploration.sceneY)
                                    {
                                        owner.beginAction(FaceAction{2});
                                    }
                                    if (ayp > view.state.exploration.sceneY)
                                    {
                                        owner.beginAction(FaceAction{1});
                                    }
                                    if ((co_await interactGuiGame()).interacted)
                                    {
                                        walking = 0;
                                    }
                                }
                                else
                                {
                                    if (!canWalkInScene(view, axp, ayp))
                                    {
                                        int minstep = 4096;
                                        for (int i = 0; i < 4; i++)
                                        {
                                            int axp1 = axp, ayp1 = ayp;
                                            switch (i)
                                            {
                                            case 0: axp1 = axp - 1; break;
                                            case 1: ayp1 = ayp + 1; break;
                                            case 2: ayp1 = ayp - 1; break;
                                            case 3: axp1 = axp + 1; break;
                                            }
                                            if (axp1 >= 0 && axp1 < 64 && ayp1 >= 0 && ayp1 < 64)
                                            {
                                                int step = navigation->pathCost[axp1][ayp1];
                                                if (step >= 0 && minstep > step)
                                                {
                                                    gotoevent_local = i;
                                                    minstep = step;
                                                }
                                            }
                                        }
                                        if (gotoevent_local >= 0)
                                        {
                                            switch (gotoevent_local)
                                            {
                                            case 0: axp = axp - 1; break;
                                            case 1: ayp = ayp + 1; break;
                                            case 2: ayp = ayp - 1; break;
                                            case 3: axp = axp + 1; break;
                                            }
                                            gotoevent_local = 3 - gotoevent_local;
                                        }
                                    }
                                }
                            }
                            moveman(view.state.exploration.sceneX, view.state.exploration.sceneY, axp, ayp);
                            navigation->currentStep = navigation->pathCost[axp][ayp] - 1;
                        }
                        else
                        {
                            walking = 0;
                        }
                    }
                    else
                    {
                        walking = 0;
                    }
                    input.setButton(0);
                }
                break;
            default: break;
            }
        }

        // 行走处理
        if (walking > 0)
        {
            switch (walking)
            {
            case 1:
            {
                speed++;
                localStillcount = 0;
                if (speed == 1 || speed >= 5)
                {
                    auto step = co_await stepGuiGame(view.state.exploration.sceneFacing);
                    if (step.event || step.transition) walking = speed = 0;
                }
                break;
            }
            case 2:
            {
                if (navigation->currentStep >= 0)
                {
                    if (signof(navigation->pathY[navigation->currentStep] - view.state.exploration.sceneY) < 0)
                    {
                        owner.beginAction(FaceAction{2});
                    }
                    else if (signof(navigation->pathY[navigation->currentStep] - view.state.exploration.sceneY) > 0)
                    {
                        owner.beginAction(FaceAction{1});
                    }
                    else if (signof(navigation->pathX[navigation->currentStep] - view.state.exploration.sceneX) > 0)
                    {
                        owner.beginAction(FaceAction{3});
                    }
                    else
                    {
                        owner.beginAction(FaceAction{0});
                    }
                    if (abs(view.state.exploration.sceneX - navigation->pathX[navigation->currentStep]) + abs(view.state.exploration.sceneY - navigation->pathY[navigation->currentStep]) != 1)
                        walking = 0;
                    else
                    {
                        auto step = co_await stepGuiGame(view.state.exploration.sceneFacing, StepMode::Path);
                        if (!step.moved || step.event || step.transition) walking = speed = 0;
                    }
                    navigation->currentStep--;
                }
                else
                {
                    walking = 0;
                    if (gotoevent_local >= 0)
                    {
                        owner.beginAction(FaceAction{gotoevent_local});
                        render.requestFrame();
                        co_await interactGuiGame();
                    }
                }
                break;
            }
            }
            render.requestFrame();
        }

        if (releaseAfterStep && walking == 1)
        {
            walking = 0;
            speed = 0;
        }

        input.setKey(0);
        input.setButton(0);

        if ((walking | speed) == 0)
        {
            if (preferences.sceneAnimationMode > 0)
            {
                render.requestFrame();
            }
            co_await input.waitForInput(std::chrono::milliseconds(40));
        }
        else
        {
            co_await input.waitForInput(std::chrono::milliseconds(preferences.walkSpeed2));
        }
    }

    co_return 0;
}

UiTask<void> GuiExplorationInput::showSceneName(int snum)
{
    co_await sceneName(snum);
    co_return;
}

UiTask<void> GuiExplorationInput::sceneName(int snum)
{
    if (snum < 0 || snum >= 201)
    {
        co_return;
    }
    std::string name = cp950toutf8(view.state.campaign.scenes[snum].Name, sizeof(view.state.campaign.scenes[snum].Name));
    int nameLen = static_cast<int>(std::find(std::begin(view.state.campaign.scenes[snum].Name),
                                       std::end(view.state.campaign.scenes[snum].Name), '\0')
        - std::begin(view.state.campaign.scenes[snum].Name));
    auto nameLayer = render.layer([&]
        {
            render.drawTextWithRectNoUpdate(name, preferences.centerX - nameLen * 5 + 7, 100,
                nameLen * 10 + 6, render.colColor(5), render.colColor(7));
        });
    render.requestFrame();
    if (view.state.campaign.scenes[snum].EntranceMusic >= 0)
    {
        audio.stopMusic();
        audio.playMusic(view.state.campaign.scenes[snum].EntranceMusic, -1);
    }
    co_await input.tasks().delay(std::chrono::milliseconds(500));
}

} // namespace kysppc
