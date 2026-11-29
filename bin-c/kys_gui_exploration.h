#pragma once
#include "kys_backend.h"
#include "kys_gui_menus.h"
namespace kysppc
{
class GuiExplorationInput
{
public:
    GuiExplorationInput(Game& game, GuiRenderer& renderer, GuiInput& events, GuiMenus& menu,
        GuiPreferences& settings, GuiAnimationState& clock, AudioPlayer& player, const GuiSessionCallbacks& callbacks)
        : view(game.view()), owner(game), render(renderer), input(events), menus(menu), preferences(settings),
          animation(clock), audio(player), session(callbacks) {}
    void reset() { navigation->currentStep = 0; animation.ambientFrame = 0; animation.sceneIdle = false; }
    UiTask<void> walk();
    UiTask<int> walkInScene();
    UiTask<void> showSceneName(int snum);
    UiTask<void> sceneName(int snum);
private:
    void drawCursor();
    UiTask<StepResult> stepGuiGame(int direction, StepMode mode = StepMode::Keyboard);
    UiTask<InteractionReport> interactGuiGame();
    void findWay(int x1, int y1);
    void moveman(int x1, int y1, int x2, int y2);
    GameView view;
    Game& owner;
    GuiRenderer& render;
    GuiInput& input;
    GuiMenus& menus;
    GuiPreferences& preferences;
    GuiAnimationState& animation;
    AudioPlayer& audio;
    const GuiSessionCallbacks& session;
    struct Navigation
    {
        int16_t pathX[480 * 480]{}, pathY[480 * 480]{};
        int pathCost[480][480]{};
        int currentStep = 0;
    };
    std::unique_ptr<Navigation> navigation = std::make_unique<Navigation>();
};
}
