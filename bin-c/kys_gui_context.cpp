#include "kys_gui_resources.h"
#include "kys_gui_context.h"
#include "kys_presentation.h"

namespace kysppc
{

GuiRenderer::GuiRenderer(GameView source, GuiDisplayState& display, GuiAnimationState& clock, GuiPreferences& settings, AudioPlayer& player) : display(display), preferences(settings), audio(player), view(source), animation(clock), gui(std::make_unique<Data>()) { }
GuiRenderer::~GuiRenderer() = default;
GuiSession::GuiSession(Game& game) : view(game.view()), owner(game)
{
    callbacks.driveGuiGameOperation = [this] { driveGuiGameOperation(); };
    callbacks.driveGuiGameStep = [this] { driveGuiGameStep(); };
    callbacks.playGuiGameEvents = [this] { playGuiGameEvents(); };
    callbacks.resetPresentation = [this] { resetPresentation(); };
    callbacks.playScreenFade = [this](bool out) { playScreenFade(out); };
    callbacks.showSceneName = [this](int scene) { exploration.showSceneName(scene); };
    callbacks.walkInScene = [this] { return exploration.walkInScene(); };
    callbacks.useGuiItem = [this](int item) { return useGuiItem(item); };
    callbacks.useGuiPartySkill = [this](PartySkill skill) { return useGuiPartySkill(skill); };
    input.setQuitHandler([this] { menus.quitConfirm(); });
}

SceneImage GuiRenderer::sceneImage() const
{
    auto image = *captureSceneImage(view.state);
    if (image.event >= 0) return image;
    if (animation.sceneIdle) image.step = 0;
    // Ambient animation is a display clock. The script-defined current/start/end
    // pictures stay authoritative; rendering never advances those record words.
    for (auto& object : image.objects)
    {
        const int first = object[7], last = object[6];
        if (first < last)
        {
            const unsigned frames = (last - first) / 2 + 1;
            const unsigned initial = object[5] >= first && object[5] <= last ? (object[5] - first) / 2 : 0;
            object[5] = first + 2 * ((initial + animation.ambientFrame) % frames);
        }
    }
    return image;
}

} // namespace kysppc
