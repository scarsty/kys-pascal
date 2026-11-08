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
#define NOMINMAX
#include <windows.h>
#endif

namespace kysppc
{

static int signof(int x)
{
    return (x > 0) ? 1 : (x < 0) ? -1 :
                                   0;
}

StepResult GuiExplorationInput::stepGuiGame(int direction, StepMode mode)
{
    const int x = view.state.control.location == 0 ? view.state.exploration.worldX : view.state.exploration.sceneX;
    const int y = view.state.control.location == 0 ? view.state.exploration.worldY : view.state.exploration.sceneY;
    const int scene = view.state.exploration.currentScene, where = view.state.control.location;
    const auto outcome = owner.beginAction(StepAction{direction, mode});
    StepResult result{view.state.control.location == 0 ? (x != view.state.exploration.worldX || y != view.state.exploration.worldY) : (x != view.state.exploration.sceneX || y != view.state.exploration.sceneY),
        hasAutomaticWork(view.state) || needsGameInput(view.state), where != view.state.control.location || scene != view.state.exploration.currentScene, outcome};
    animation.sceneIdle = false;
    if (result.outcome.accepted) session.driveGuiGameOperation();
    result.transition = result.transition || where != view.state.control.location || scene != view.state.exploration.currentScene;
    session.playGuiGameEvents();
    return result;
}
InteractionReport GuiExplorationInput::interactGuiGame()
{
    auto result = owner.interact();
    if (result.outcome.accepted) session.driveGuiGameOperation();
    session.playGuiGameEvents();
    return result;
}
// ---- 等待按键 ----

int GuiMenus::waitAnyKey()
{

    input.setKey(0);
    input.setButton(0);
    while (input.poll() || true)
    {
        input.checkBasicEvent();
        if (input.event().type == SDL_EVENT_KEY_UP || input.event().type == SDL_EVENT_MOUSE_BUTTON_UP)
        {
            if (input.event().key.key != 0 || input.event().button.button != 0)
            {
                break;
            }
        }
        SDL_Delay(20);
    }
    int result = input.event().key.key;
    if (input.event().type == SDL_EVENT_MOUSE_BUTTON_UP)
    {
        if (input.event().button.button == SDL_BUTTON_LEFT)
        {
            result = SDLK_SPACE;
            if (preferences.cellPhone == 1)
            {
                int x, y;
                input.getMouseState(x, y);
                if (x > preferences.centerX * 2 - 100 && y < 100)
                {
                    result = SDLK_Y;    // 右上角触摸 -> Y键（用于脚本36号事件确认）
                }
            }
        }
        if (input.event().button.button == SDL_BUTTON_RIGHT)
        {
            result = SDLK_ESCAPE;
        }
    }
    input.setKey(0);
    input.setButton(0);
    return result;
}

// ---- 行走（严格按Pascal版: 连续按键+速度加速+动画+鼠标寻路） ----

void GuiExplorationInput::walk()
{
    if (view.state.control.location >= 3)
    {
        return;
    }

    uint32_t next_time = SDL_GetTicks();
    uint32_t next_time2 = SDL_GetTicks();
    uint32_t next_time3 = SDL_GetTicks();

    int walking = 0;
    int speed = 0;
    int gotoEntrance = -1;
    render.drawMMap();
    render.updateAllScreen();
    animation.mainMapStill = 0;
    animation.mainMapStillCount = 0;

    while (true)
    {
        if (view.state.control.location >= 3)
        {
            break;
        }

        uint32_t now = SDL_GetTicks();

        // 每200ms换色
        if ((int)(now - next_time2) > 0)
        {
            render.changeCol();
            next_time2 = now + 200;
        }
        // 每40ms云动画
        if ((int)(now - next_time3) > 0 && preferences.worldAnimationEnabled > 0)
        {
            render.advanceClouds();
            next_time3 = now + 40;
        }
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
        while (input.poll())
        {
            input.checkBasicEvent();
            switch (input.event().type)
            {
            case SDL_EVENT_KEY_DOWN:
                if (input.event().key.key == SDLK_LEFT)
                {
                    owner.beginAction(FaceAction{2});
                    walking = 1;
                    releaseAfterStep = false;
                }
                if (input.event().key.key == SDLK_RIGHT)
                {
                    owner.beginAction(FaceAction{1});
                    walking = 1;
                    releaseAfterStep = false;
                }
                if (input.event().key.key == SDLK_UP)
                {
                    owner.beginAction(FaceAction{0});
                    walking = 1;
                    releaseAfterStep = false;
                }
                if (input.event().key.key == SDLK_DOWN)
                {
                    owner.beginAction(FaceAction{3});
                    walking = 1;
                    releaseAfterStep = false;
                }
                break;
            case SDL_EVENT_KEY_UP:
            {
                const bool* ks = SDL_GetKeyboardState(nullptr);
                if (walking == 1 && !ks[SDL_SCANCODE_LEFT] && !ks[SDL_SCANCODE_RIGHT] && !ks[SDL_SCANCODE_UP] && !ks[SDL_SCANCODE_DOWN])
                {
                    if (speed == 0)
                    {
                        releaseAfterStep = true;
                    }
                    else
                    {
                        walking = 0;
                        speed = 0;
                    }
                }
                if (input.event().key.key == SDLK_ESCAPE)
                {
                    menus.menuEsc();
                    navigation->currentStep = -1;
                    walking = 0;
                    speed = 0;
                }
                break;
            }
            case SDL_EVENT_MOUSE_MOTION:
                if (preferences.showVirtualKey == 0)
                {
                    int mx2, my2;
                    input.getMouseState(mx2, my2);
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
            case SDL_EVENT_MOUSE_BUTTON_UP:
                if (input.event().button.button == SDL_BUTTON_RIGHT)
                {
                    input.setButton(0);
                    menus.menuEsc();
                    navigation->currentStep = -1;
                    walking = 0;
                }
                if (input.event().button.button == SDL_BUTTON_LEFT && preferences.touchWalk)
                {
                    walking = 2;
                    int axp, ayp;
                    input.getMapPositionFromScreen(axp, ayp, input.event().button.x, input.event().button.y, view.state.exploration.worldX, view.state.exploration.worldY);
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
                    stepGuiGame(view.state.exploration.worldFacing);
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
                        stepGuiGame(gotoEntrance);
                        session.playGuiGameEvents();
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
                    if (abs(view.state.exploration.worldX - navigation->pathX[navigation->currentStep]) + abs(view.state.exploration.worldY - navigation->pathY[navigation->currentStep]) != 1 || !stepGuiGame(view.state.exploration.worldFacing, StepMode::Path).moved)
                        walking = 0;
                    navigation->currentStep--;
                }
                break;
            }
            }
            render.redraw();
            render.updateAllScreen();
            if (view.state.control.location == 1)
            {
                walking = 0;
                animation.mainMapStep = 0;
                animation.mainMapStill = 0;
                animation.mainMapStillCount = 0;
                speed = 0;
                if (preferences.worldAnimationEnabled == 0)
                {
                    render.redraw();
                    render.updateAllScreen();
                }
            }
        }

        // 进入场景后行走
        if (view.state.control.location == 1)
        {
            walkInScene();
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
                render.redraw();
                int axp2, ayp2;
                input.getMousePosition(axp2, ayp2, view.state.exploration.worldX, view.state.exploration.worldY);
                TPosition pos = render.getPositionOnScreen(axp2, ayp2, view.state.exploration.worldX, view.state.exploration.worldY);
                render.drawMPic(1, pos.x, pos.y, 0, 50, 0, 0);
                render.updateAllScreen();
            }
            SDL_Delay(40);
        }
        else
        {
            SDL_Delay(preferences.walkSpeed);
        }
    }
}

// ---- 场景行走（严格按Pascal版: 连续按键+出口/跳转+NPC动画+鼠标寻路） ----

bool GuiSession::startNewGame()
{
    owner.beginAction(BeginNewGameAction{});
    driveGuiGameOperation();
    return view.state.control.campaignStarted;
}

int GuiExplorationInput::walkInScene()
{
    uint32_t next_time = SDL_GetTicks();
    reset();
    int walking = 0;
    int amiCount = 0;
    int speed = 0;
    int localStillcount = 0;
    int gotoevent_local = -1;

    render.initialScene();
    render.drawScene();
    showSceneName(view.state.exploration.currentScene);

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
            render.advanceSceneAnimation();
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
        while (input.poll())
        {
            input.checkBasicEvent();
            switch (input.event().type)
            {
            case SDL_EVENT_KEY_UP:
            {
                const bool* ks = SDL_GetKeyboardState(nullptr);
                if (walking == 1 && !ks[SDL_SCANCODE_LEFT] && !ks[SDL_SCANCODE_RIGHT] && !ks[SDL_SCANCODE_UP] && !ks[SDL_SCANCODE_DOWN])
                {
                    if (speed == 0)
                    {
                        releaseAfterStep = true;
                    }
                    else
                    {
                        walking = 0;
                        speed = 0;
                    }
                }
                if (input.event().key.key == SDLK_ESCAPE)
                {
                    menus.menuEsc();
                    walking = 0;
                    speed = 0;
                }
                if (input.event().key.key == SDLK_RETURN || input.event().key.key == SDLK_SPACE)
                {
                    interactGuiGame();
                }
                break;
            }
            case SDL_EVENT_KEY_DOWN:
                if (input.event().key.key == SDLK_LEFT)
                {
                    owner.beginAction(FaceAction{2});
                    walking = 1;
                    releaseAfterStep = false;
                }
                if (input.event().key.key == SDLK_RIGHT)
                {
                    owner.beginAction(FaceAction{1});
                    walking = 1;
                    releaseAfterStep = false;
                }
                if (input.event().key.key == SDLK_UP)
                {
                    owner.beginAction(FaceAction{0});
                    walking = 1;
                    releaseAfterStep = false;
                }
                if (input.event().key.key == SDLK_DOWN)
                {
                    owner.beginAction(FaceAction{3});
                    walking = 1;
                    releaseAfterStep = false;
                }
                break;
            case SDL_EVENT_MOUSE_BUTTON_UP:
                if (input.event().button.button == SDL_BUTTON_RIGHT)
                {
                    menus.menuEsc();
                    navigation->currentStep = 0;
                    walking = 0;
                    speed = 0;
                    if (view.state.control.location == 0)
                    {
                        if (view.state.exploration.currentScene >= 0 && view.state.campaign.scenes[view.state.exploration.currentScene].ExitMusic >= 0)
                        {
                            audio.stopMusic();
                            audio.playMusic(view.state.campaign.scenes[view.state.exploration.currentScene].ExitMusic, -1);
                        }
                        render.redraw();
                        render.updateAllScreen();
                        return 0;
                    }
                }
                if (input.event().button.button == SDL_BUTTON_MIDDLE)
                {
                    interactGuiGame();
                }
                if (input.event().button.button == SDL_BUTTON_LEFT && preferences.touchWalk)
                {
                    if (walking == 0)
                    {
                        walking = 2;
                        int axp, ayp;
                        input.getMapPositionFromScreen(axp, ayp, input.event().button.x, input.event().button.y, view.state.exploration.sceneX, view.state.exploration.sceneY, view.state.campaign.sceneTiles[view.state.exploration.currentScene][4][view.state.exploration.sceneX][view.state.exploration.sceneY]);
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
                                    if (interactGuiGame().interacted)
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
                    auto step = stepGuiGame(view.state.exploration.sceneFacing);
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
                        auto step = stepGuiGame(view.state.exploration.sceneFacing, StepMode::Path);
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
                        render.redraw();
                        interactGuiGame();
                    }
                }
                break;
            }
            }
            render.redraw();
            render.updateAllScreen();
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
                render.redraw();
                if (walking == 0)
                {
                    int axp2, ayp2;
                    input.getMousePosition(axp2, ayp2, view.state.exploration.sceneX, view.state.exploration.sceneY, view.state.campaign.sceneTiles[view.state.exploration.currentScene][4][view.state.exploration.sceneX][view.state.exploration.sceneY]);
                    if (axp2 >= 0 && axp2 < 64 && ayp2 >= 0 && ayp2 < 64)
                    {
                        TPosition pos = render.getPositionOnScreen(axp2, ayp2, view.state.exploration.sceneX, view.state.exploration.sceneY);
                        render.drawMPic(1, pos.x, pos.y - view.state.campaign.sceneTiles[view.state.exploration.currentScene][4][axp2][ayp2], 0, 50, 0, 0);
                    }
                }
                render.updateAllScreen();
            }
            SDL_Delay(40);
        }
        else
        {
            SDL_Delay(preferences.walkSpeed2);
        }
    }

    return 0;
}

void GuiExplorationInput::showSceneName(int snum)
{
    if (snum < 0 || snum >= 201)
    {
        return;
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
    render.updateAllScreen();
    if (view.state.campaign.scenes[snum].EntranceMusic >= 0)
    {
        audio.stopMusic();
        audio.playMusic(view.state.campaign.scenes[snum].EntranceMusic, -1);
    }
    SDL_Delay(500);
}

} // namespace kysppc
