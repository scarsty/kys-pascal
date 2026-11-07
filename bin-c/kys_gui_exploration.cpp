#include "kys_battle_gui.h"
#include "kys_queries.h"
#include "kys_gui_context.h"
#include "kys_gui_path.h"
#include "kys_content_io.h"
#include "kys_frontend.h"
#include "kys_presenter.h"

#include "INIReader.h"
#include "filefunc.h"
#include "kys_draw.h"
#include "kys_audio.h"
#include "kys_engine_draw.h"
#include "kys_engine_text.h"
#include "kys_gui_platform.h"
#include "kys_gui_startup.h"
#include "kys_gui_exploration.h"
#include "kys_gui_menu.h"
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

static StepResult stepGuiGame(GuiContext& game, int direction, StepMode mode = StepMode::Keyboard)
{
    const int x = game.view.state.location == 0 ? game.view.state.worldX : game.view.state.sceneX;
    const int y = game.view.state.location == 0 ? game.view.state.worldY : game.view.state.sceneY;
    const int scene = game.view.state.currentScene, where = game.view.state.location;
    const auto outcome = game.owner.beginAction(StepAction{direction, mode});
    StepResult result{game.view.state.location == 0 ? (x != game.view.state.worldX || y != game.view.state.worldY) : (x != game.view.state.sceneX || y != game.view.state.sceneY),
        hasAutomaticWork(game.view.state) || needsGameInput(game.view.state), where != game.view.state.location || scene != game.view.state.currentScene, outcome};
    game.animation.sceneIdle = false;
    if (result.outcome.accepted) driveGuiGameOperation(game);
    result.transition = result.transition || where != game.view.state.location || scene != game.view.state.currentScene;
    playGuiGameEvents(game);
    return result;
}
static InteractionReport interactGuiGame(GuiContext& game)
{
    auto result = game.owner.interact();
    if (result.outcome.accepted) driveGuiGameOperation(game);
    playGuiGameEvents(game);
    return result;
}
// ---- 等待按键 ----

int waitAnyKey(GuiContext& game)
{

    game.gui->event.key.key = 0;
    game.gui->event.button.button = 0;
    while (SDL_PollEvent(&game.gui->event) || true)
    {
        checkBasicEvent(game);
        if (game.gui->event.type == SDL_EVENT_KEY_UP || game.gui->event.type == SDL_EVENT_MOUSE_BUTTON_UP)
        {
            if (game.gui->event.key.key != 0 || game.gui->event.button.button != 0)
            {
                break;
            }
        }
        SDL_Delay(20);
    }
    int result = game.gui->event.key.key;
    if (game.gui->event.type == SDL_EVENT_MOUSE_BUTTON_UP)
    {
        if (game.gui->event.button.button == SDL_BUTTON_LEFT)
        {
            result = SDLK_SPACE;
            if (game.gui->cellPhone == 1)
            {
                int x, y;
                getMouseState(*game.gui, x, y);
                if (x > game.gui->centerX * 2 - 100 && y < 100)
                {
                    result = SDLK_Y;    // 右上角触摸 -> Y键（用于脚本36号事件确认）
                }
            }
        }
        if (game.gui->event.button.button == SDL_BUTTON_RIGHT)
        {
            result = SDLK_ESCAPE;
        }
    }
    game.gui->event.key.key = 0;
    game.gui->event.button.button = 0;
    return result;
}

// ---- 行走（严格按Pascal版: 连续按键+速度加速+动画+鼠标寻路） ----

void walk(GuiContext& game)
{
    if (game.view.state.location >= 3)
    {
        return;
    }

    uint32_t next_time = SDL_GetTicks();
    uint32_t next_time2 = SDL_GetTicks();
    uint32_t next_time3 = SDL_GetTicks();

    int walking = 0;
    int speed = 0;
    int gotoEntrance = -1;
    game.render.drawMMap();
    game.render.updateScreen(game.gui->surfaces().screen, 0, 0, game.render.screenWidth(), game.render.screenHeight());
    game.animation.mainMapStill = 0;
    game.animation.mainMapStillCount = 0;

    while (true)
    {
        if (game.view.state.location >= 3)
        {
            break;
        }

        uint32_t now = SDL_GetTicks();

        // 每200ms换色
        if ((int)(now - next_time2) > 0)
        {
            changeCol(game);
            next_time2 = now + 200;
        }
        // 每40ms云动画
        if ((int)(now - next_time3) > 0 && game.gui->worldAnimationEnabled > 0)
        {
            for (int i = 0; i < game.gui->cloudAmount && i < (int)game.gui->cloud.size(); i++)
            {
                game.gui->cloud[i].Positionx += game.gui->cloud[i].Speedx;
                game.gui->cloud[i].Positiony += game.gui->cloud[i].Speedy;
                if (game.gui->cloud[i].Positionx > 17279 || game.gui->cloud[i].Positionx < 0 || game.gui->cloud[i].Positiony > 8639 || game.gui->cloud[i].Positiony < 0)
                {
                    cloudCreateOnSide(*game.gui, i);
                }
            }
            next_time3 = now + 40;
        }
        // 每320ms步伐动画
        if ((int)(now - next_time) > 0 && game.view.state.location == 0)
        {
            if (walking == 0)
            {
                game.animation.mainMapStillCount++;
            }
            else
            {
                game.animation.mainMapStillCount = 0;
            }
            if (game.animation.mainMapStillCount >= 10)
            {
                game.animation.mainMapStill = 1;
                game.animation.mainMapStep++;
                if (game.animation.mainMapStep > 6)
                {
                    game.animation.mainMapStep = 1;
                }
            }
            next_time = now + 320;
        }

        // Drain input before rendering; a quick press/release still takes one step.
        bool releaseAfterStep = false;
        while (SDL_PollEvent(&game.gui->event))
        {
            checkBasicEvent(game);
            switch (game.gui->event.type)
            {
            case SDL_EVENT_KEY_DOWN:
                if (game.gui->event.key.key == SDLK_LEFT)
                {
                    game.owner.beginAction(FaceAction{2});
                    walking = 1;
                    releaseAfterStep = false;
                }
                if (game.gui->event.key.key == SDLK_RIGHT)
                {
                    game.owner.beginAction(FaceAction{1});
                    walking = 1;
                    releaseAfterStep = false;
                }
                if (game.gui->event.key.key == SDLK_UP)
                {
                    game.owner.beginAction(FaceAction{0});
                    walking = 1;
                    releaseAfterStep = false;
                }
                if (game.gui->event.key.key == SDLK_DOWN)
                {
                    game.owner.beginAction(FaceAction{3});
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
                if (game.gui->event.key.key == SDLK_ESCAPE)
                {
                    menuEsc(game);
                    game.navigation->currentStep = -1;
                    walking = 0;
                    speed = 0;
                }
                break;
            }
            case SDL_EVENT_MOUSE_MOTION:
                if (game.gui->showVirtualKey == 0)
                {
                    int mx2, my2;
                    getMouseState(*game.gui, mx2, my2);
                    if (mx2 < game.gui->centerX && my2 < game.gui->centerY)
                    {
                        game.owner.beginAction(FaceAction{2});
                    }
                    if (mx2 > game.gui->centerX && my2 < game.gui->centerY)
                    {
                        game.owner.beginAction(FaceAction{0});
                    }
                    if (mx2 < game.gui->centerX && my2 > game.gui->centerY)
                    {
                        game.owner.beginAction(FaceAction{3});
                    }
                    if (mx2 > game.gui->centerX && my2 > game.gui->centerY)
                    {
                        game.owner.beginAction(FaceAction{1});
                    }
                }
                break;
            case SDL_EVENT_MOUSE_BUTTON_UP:
                if (game.gui->event.button.button == SDL_BUTTON_RIGHT)
                {
                    game.gui->event.button.button = 0;
                    menuEsc(game);
                    game.navigation->currentStep = -1;
                    walking = 0;
                }
                if (game.gui->event.button.button == SDL_BUTTON_LEFT && game.gui->touchWalk)
                {
                    walking = 2;
                    int axp, ayp;
                    getMapPositionFromScreen(*game.gui, axp, ayp, game.gui->event.button.x, game.gui->event.button.y, game.view.state.worldX, game.view.state.worldY);
                    if (ayp >= 0 && ayp <= 479 && axp >= 0 && axp <= 479)
                    {
                        memset(game.navigation->pathCost, 0xFF, sizeof(game.navigation->pathCost));
                        findWay(game, game.view.state.worldX, game.view.state.worldY);
                        gotoEntrance = -1;
                        if (game.view.content.buildY[axp][ayp] > 0 && game.view.derived.entrance[axp][ayp] < 0)
                        {
                            int bx = game.view.content.buildX[axp][ayp];
                            int by = game.view.content.buildY[axp][ayp];
                            axp = bx;
                            ayp = by;
                            auto setBuildingEntrance = [&]()
                            {
                                for (int i1 = bx - 3; i1 <= bx; i1++)
                                {
                                    for (int i2 = by - 3; i2 <= by; i2++)
                                    {
                                        if (i1 >= 0 && i2 >= 0 && game.view.derived.entrance[i1][i2] >= 0 && game.view.content.buildX[i1][i2] == bx && game.view.content.buildY[i1][i2] == by)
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
                        if (game.view.derived.entrance[axp][ayp] >= 0)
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
                                    int step = game.navigation->pathCost[axp1][ayp1];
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
                        moveman(game, game.view.state.worldX, game.view.state.worldY, axp, ayp);
                        game.navigation->currentStep = game.navigation->pathCost[axp][ayp] - 1;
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
            game.animation.mainMapStill = 0;
            game.animation.mainMapStillCount = 0;
            switch (walking)
            {
            case 1:
            {
                speed++;
                if (speed == 1 || speed >= 5)
                {
                    game.animation.mainMapStep++;
                    if (game.animation.mainMapStep >= 7)
                    {
                        game.animation.mainMapStep = 1;
                    }
                    stepGuiGame(game, game.view.state.worldFacing);
                }
                break;
            }
            case 2:
            {
                if (game.navigation->currentStep < 0)
                {
                    walking = 0;
                    if (gotoEntrance >= 0)
                    {
                        stepGuiGame(game, gotoEntrance);
                        playGuiGameEvents(game);
                    }
                }
                else
                {
                    game.animation.mainMapStill = 0;
                    if (signof(game.navigation->pathX[game.navigation->currentStep] - game.view.state.worldX) < 0)
                    {
                        game.owner.beginAction(FaceAction{0});
                    }
                    else if (signof(game.navigation->pathX[game.navigation->currentStep] - game.view.state.worldX) > 0)
                    {
                        game.owner.beginAction(FaceAction{3});
                    }
                    else if (signof(game.navigation->pathY[game.navigation->currentStep] - game.view.state.worldY) > 0)
                    {
                        game.owner.beginAction(FaceAction{1});
                    }
                    else
                    {
                        game.owner.beginAction(FaceAction{2});
                    }
                    game.animation.mainMapStep++;
                    if (game.animation.mainMapStep >= 7)
                    {
                        game.animation.mainMapStep = 1;
                    }
                    if (abs(game.view.state.worldX - game.navigation->pathX[game.navigation->currentStep]) + abs(game.view.state.worldY - game.navigation->pathY[game.navigation->currentStep]) != 1 || !stepGuiGame(game, game.view.state.worldFacing, StepMode::Path).moved)
                        walking = 0;
                    game.navigation->currentStep--;
                }
                break;
            }
            }
            game.render.redraw();
            game.render.updateScreen(game.gui->surfaces().screen, 0, 0, game.render.screenWidth(), game.render.screenHeight());
            if (game.view.state.location == 1)
            {
                walking = 0;
                game.animation.mainMapStep = 0;
                game.animation.mainMapStill = 0;
                game.animation.mainMapStillCount = 0;
                speed = 0;
                if (game.gui->worldAnimationEnabled == 0)
                {
                    game.render.redraw();
                    game.render.updateScreen(game.gui->surfaces().screen, 0, 0, game.render.screenWidth(), game.render.screenHeight());
                }
            }
        }

        // 进入场景后行走
        if (game.view.state.location == 1)
        {
            walkInScene(game);
        }

        if (releaseAfterStep && walking == 1)
        {
            walking = 0;
            speed = 0;
        }

        game.gui->event.key.key = 0;
        game.gui->event.button.button = 0;

        if (walking == 0)
        {
            if (game.gui->worldAnimationEnabled > 0)
            {
                game.render.redraw();
                int axp2, ayp2;
                getMousePosition(*game.gui, axp2, ayp2, game.view.state.worldX, game.view.state.worldY);
                TPosition pos = game.render.getPositionOnScreen(axp2, ayp2, game.view.state.worldX, game.view.state.worldY);
                game.render.drawMPic(1, pos.x, pos.y, 0, 50, 0, 0);
                game.render.updateScreen(game.gui->surfaces().screen, 0, 0, game.render.screenWidth(), game.render.screenHeight());
            }
            SDL_Delay(40);
        }
        else
        {
            SDL_Delay(game.gui->walkSpeed);
        }
    }
}

// ---- 场景行走（严格按Pascal版: 连续按键+出口/跳转+NPC动画+鼠标寻路） ----

bool startNewGame(GuiContext& game)
{
    game.owner.beginAction(BeginNewGameAction{static_cast<uint32_t>(time(nullptr))});
    driveGuiGameOperation(game);
    return game.view.state.campaignStarted;
}

int walkInScene(GuiContext& game)
{
    uint32_t next_time = SDL_GetTicks();
    game.resetPresentation();
    int walking = 0;
    int amiCount = 0;
    int speed = 0;
    int localStillcount = 0;
    int gotoevent_local = -1;

    game.render.initialScene();
    game.render.drawScene();
    showSceneName(game, game.view.state.currentScene);

    while (true)
    {
        if (game.view.state.location != 1)
        {
            break;
        }
        uint32_t now = SDL_GetTicks();
        // 每200ms NPC动画+换色
        if ((int)(now - next_time) > 0)
        {
            ++game.animation.ambientFrame;
            if (game.gui->sceneAnimationMode != 0)
            {
                game.render.initialScene(1);
            }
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
                game.animation.sceneIdle = true;
                localStillcount = 0;
            }
            next_time = now + 200;
            amiCount++;
            changeCol(game);
        }

        // Drain input before rendering; a quick press/release still takes one step.
        bool releaseAfterStep = false;
        while (SDL_PollEvent(&game.gui->event))
        {
            checkBasicEvent(game);
            switch (game.gui->event.type)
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
                if (game.gui->event.key.key == SDLK_ESCAPE)
                {
                    menuEsc(game);
                    walking = 0;
                    speed = 0;
                }
                if (game.gui->event.key.key == SDLK_RETURN || game.gui->event.key.key == SDLK_SPACE)
                {
                    interactGuiGame(game);
                }
                break;
            }
            case SDL_EVENT_KEY_DOWN:
                if (game.gui->event.key.key == SDLK_LEFT)
                {
                    game.owner.beginAction(FaceAction{2});
                    walking = 1;
                    releaseAfterStep = false;
                }
                if (game.gui->event.key.key == SDLK_RIGHT)
                {
                    game.owner.beginAction(FaceAction{1});
                    walking = 1;
                    releaseAfterStep = false;
                }
                if (game.gui->event.key.key == SDLK_UP)
                {
                    game.owner.beginAction(FaceAction{0});
                    walking = 1;
                    releaseAfterStep = false;
                }
                if (game.gui->event.key.key == SDLK_DOWN)
                {
                    game.owner.beginAction(FaceAction{3});
                    walking = 1;
                    releaseAfterStep = false;
                }
                break;
            case SDL_EVENT_MOUSE_BUTTON_UP:
                if (game.gui->event.button.button == SDL_BUTTON_RIGHT)
                {
                    menuEsc(game);
                    game.navigation->currentStep = 0;
                    walking = 0;
                    speed = 0;
                    if (game.view.state.location == 0)
                    {
                        if (game.view.state.currentScene >= 0 && game.view.state.scenes[game.view.state.currentScene].ExitMusic >= 0)
                        {
                            game.gui->audio.stopMusic();
                            game.gui->audio.playMusic(game.view.state.scenes[game.view.state.currentScene].ExitMusic, -1);
                        }
                        game.render.redraw();
                        game.render.updateScreen(game.gui->surfaces().screen, 0, 0, game.render.screenWidth(), game.render.screenHeight());
                        return 0;
                    }
                }
                if (game.gui->event.button.button == SDL_BUTTON_MIDDLE)
                {
                    interactGuiGame(game);
                }
                if (game.gui->event.button.button == SDL_BUTTON_LEFT && game.gui->touchWalk)
                {
                    if (walking == 0)
                    {
                        walking = 2;
                        int axp, ayp;
                        getMapPositionFromScreen(*game.gui, axp, ayp, game.gui->event.button.x, game.gui->event.button.y, game.view.state.sceneX, game.view.state.sceneY, game.view.state.sceneTiles[game.view.state.currentScene][4][game.view.state.sceneX][game.view.state.sceneY]);
                        if (ayp >= 0 && ayp <= 63 && axp >= 0 && axp <= 63)
                        {
                            memset(game.navigation->pathCost, 0xFF, sizeof(game.navigation->pathCost));
                            findWay(game, game.view.state.sceneX, game.view.state.sceneY);
                            gotoevent_local = -1;
                            if (game.view.state.sceneTiles[game.view.state.currentScene][3][axp][ayp] >= 0)
                            {
                                if (abs(axp - game.view.state.sceneX) + abs(ayp - game.view.state.sceneY) == 1)
                                {
                                    if (axp < game.view.state.sceneX)
                                    {
                                        game.owner.beginAction(FaceAction{0});
                                    }
                                    if (axp > game.view.state.sceneX)
                                    {
                                        game.owner.beginAction(FaceAction{3});
                                    }
                                    if (ayp < game.view.state.sceneY)
                                    {
                                        game.owner.beginAction(FaceAction{2});
                                    }
                                    if (ayp > game.view.state.sceneY)
                                    {
                                        game.owner.beginAction(FaceAction{1});
                                    }
                                    if (interactGuiGame(game).interacted)
                                    {
                                        walking = 0;
                                    }
                                }
                                else
                                {
                                    if (!canWalkInScene(game.view, axp, ayp))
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
                                                int step = game.navigation->pathCost[axp1][ayp1];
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
                            moveman(game, game.view.state.sceneX, game.view.state.sceneY, axp, ayp);
                            game.navigation->currentStep = game.navigation->pathCost[axp][ayp] - 1;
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
                    game.gui->event.button.button = 0;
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
                    auto step = stepGuiGame(game, game.view.state.sceneFacing);
                    if (step.event || step.transition) walking = speed = 0;
                }
                break;
            }
            case 2:
            {
                if (game.navigation->currentStep >= 0)
                {
                    if (signof(game.navigation->pathY[game.navigation->currentStep] - game.view.state.sceneY) < 0)
                    {
                        game.owner.beginAction(FaceAction{2});
                    }
                    else if (signof(game.navigation->pathY[game.navigation->currentStep] - game.view.state.sceneY) > 0)
                    {
                        game.owner.beginAction(FaceAction{1});
                    }
                    else if (signof(game.navigation->pathX[game.navigation->currentStep] - game.view.state.sceneX) > 0)
                    {
                        game.owner.beginAction(FaceAction{3});
                    }
                    else
                    {
                        game.owner.beginAction(FaceAction{0});
                    }
                    if (abs(game.view.state.sceneX - game.navigation->pathX[game.navigation->currentStep]) + abs(game.view.state.sceneY - game.navigation->pathY[game.navigation->currentStep]) != 1)
                        walking = 0;
                    else
                    {
                        auto step = stepGuiGame(game, game.view.state.sceneFacing, StepMode::Path);
                        if (!step.moved || step.event || step.transition) walking = speed = 0;
                    }
                    game.navigation->currentStep--;
                }
                else
                {
                    walking = 0;
                    if (gotoevent_local >= 0)
                    {
                        game.owner.beginAction(FaceAction{gotoevent_local});
                        game.render.redraw();
                        interactGuiGame(game);
                    }
                }
                break;
            }
            }
            game.render.redraw();
            game.render.updateScreen(game.gui->surfaces().screen, 0, 0, game.render.screenWidth(), game.render.screenHeight());
        }

        if (releaseAfterStep && walking == 1)
        {
            walking = 0;
            speed = 0;
        }

        game.gui->event.key.key = 0;
        game.gui->event.button.button = 0;

        if ((walking | speed) == 0)
        {
            if (game.gui->sceneAnimationMode > 0)
            {
                game.render.redraw();
                if (walking == 0)
                {
                    int axp2, ayp2;
                    getMousePosition(*game.gui, axp2, ayp2, game.view.state.sceneX, game.view.state.sceneY, game.view.state.sceneTiles[game.view.state.currentScene][4][game.view.state.sceneX][game.view.state.sceneY]);
                    if (axp2 >= 0 && axp2 < 64 && ayp2 >= 0 && ayp2 < 64)
                    {
                        TPosition pos = game.render.getPositionOnScreen(axp2, ayp2, game.view.state.sceneX, game.view.state.sceneY);
                        game.render.drawMPic(1, pos.x, pos.y - game.view.state.sceneTiles[game.view.state.currentScene][4][axp2][ayp2], 0, 50, 0, 0);
                    }
                }
                game.render.updateScreen(game.gui->surfaces().screen, 0, 0, game.render.screenWidth(), game.render.screenHeight());
            }
            SDL_Delay(40);
        }
        else
        {
            SDL_Delay(game.gui->walkSpeed2);
        }
    }

    return 0;
}

void showSceneName(GuiContext& game, int snum)
{
    if (snum < 0 || snum >= 201)
    {
        return;
    }
    game.render.updateScreen(game.gui->surfaces().screen, 0, 0, game.render.screenWidth(), game.render.screenHeight());
    std::string name = cp950toutf8(game.view.state.scenes[snum].Name, sizeof(game.view.state.scenes[snum].Name));
    int nameLen = static_cast<int>(std::find(std::begin(game.view.state.scenes[snum].Name),
                                       std::end(game.view.state.scenes[snum].Name), '\0')
        - std::begin(game.view.state.scenes[snum].Name));
    game.render.drawTextWithRect(name, game.gui->centerX - nameLen * 5 + 7, 100, nameLen * 10 + 6, game.render.colColor(5), game.render.colColor(7));
    if (game.view.state.scenes[snum].EntranceMusic >= 0)
    {
        game.gui->audio.stopMusic();
        game.gui->audio.playMusic(game.view.state.scenes[snum].EntranceMusic, -1);
    }
    SDL_Delay(500);
}


} // namespace kysppc
