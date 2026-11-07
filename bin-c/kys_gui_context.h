#pragma once
#include "kys_backend.h"
#include "kys_content.h"
#include "kys_text.h"
#include "kys_gui_renderer.h"
#include "kys_dialogue_input.h"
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

struct GuiContext
{
    explicit GuiContext(Game& game) : view(game.view()), owner(game) {}
    GameView view;
    Game& owner;
    GuiAnimationState animation;
    GuiRenderer render{view, animation};
    GuiResources* gui = &render.migrationResources();
    ChineseConversion conversion;
    DialogueAdvanceState dialogueAdvance;
    std::unique_ptr<GuiNavigationCache> navigation = std::make_unique<GuiNavigationCache>();
    void resetPresentation()
    {
        navigation->currentStep = 0;
        animation.ambientFrame = 0;
        animation.sceneIdle = false;
    }
    SceneImage sceneImage() const;
};

} // namespace kysppc
