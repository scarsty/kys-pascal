#pragma once
#include "kys_backend.h"
#include "kys_content.h"
#include "kys_text.h"
#include "kys_gui_resources.h"
#include <array>

namespace kysppc
{

struct GuiExit {};

struct GuiNavigationCache
{
    int16_t pathX[480 * 480]{};
    int16_t pathY[480 * 480]{};
    int pathCost[480][480]{};
    int currentStep = 0;
};

struct GuiContext : GameView
{
    explicit GuiContext(Game& game) : GameView(game.view()), owner(game) {}
    Game& owner;
    std::unique_ptr<GuiResources> gui = std::make_unique<GuiResources>();
    ChineseConversion conversion;
    std::unique_ptr<GuiNavigationCache> navigation = std::make_unique<GuiNavigationCache>();
    int mainMapStep = 0, mainMapStill = 0, mainMapStillCount = 0;
    bool sceneIdle = false;
    unsigned ambientFrame = 0;
    void resetPresentation()
    {
        navigation->currentStep = 0;
        ambientFrame = 0;
        sceneIdle = false;
    }
    SceneImage sceneImage() const;
};

} // namespace kysppc
