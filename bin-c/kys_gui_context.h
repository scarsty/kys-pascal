#pragma once
#include "kys_backend.h"
#include "kys_content.h"
#include "kys_text.h"
#include <array>

struct GuiNavigationCache
{
    int16_t linex[480 * 480]{};
    int16_t liney[480 * 480]{};
    int PathCost[480][480]{};
    int nowstep = 0;
};

struct GuiContext : GameView
{
    explicit GuiContext(Game& game) : GameView(game.view()), owner(game) {}
    Game& owner;
    ChineseConversion conversion;
    std::unique_ptr<GuiNavigationCache> navigation = std::make_unique<GuiNavigationCache>();
    int MainMapStep = 0, MainMapStill = 0, MainMapStillcount = 0;
    bool refreshScene = true, sceneIdle = false;
    unsigned ambientFrame = 0;
    void resetPresentation()
    {
        navigation->nowstep = 0;
        ambientFrame = 0;
        sceneIdle = false;
    }
    SceneImage sceneImage() const;
};
