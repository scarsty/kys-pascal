#include "kys_gui_resources.h"
#include "kys_gui_context.h"
#include "kys_presentation.h"

namespace kysppc
{

GuiRenderer::GuiRenderer(GameView source, GuiDisplayState& display, GuiAnimationState& clock, GuiPreferences& settings, AudioPlayer& player) : display(display), preferences(settings), audio(player), view(source), animation(clock), gui(std::make_unique<Data>()) { }
GuiRenderer::~GuiRenderer() = default;
GuiSession::GuiSession(Game& game) : view(game.view()), owner(game)
{
    callbacks.driveGuiGameOperation = [this] { return driveGuiGameOperation(); };
    callbacks.driveGuiGameStep = [this] { return driveGuiGameStep(); };
    callbacks.playGuiGameEvents = [this] { return playGuiGameEvents(); };
    callbacks.resetPresentation = [this] { resetPresentation(); };
    callbacks.playScreenFade = [this](bool out) { return playScreenFade(out); };
    callbacks.showSceneName = [this](int scene) { return exploration.showSceneName(scene); };
    callbacks.walkInScene = [this] { return exploration.walkInScene(); };
    callbacks.useGuiItem = [this](int item) { return useGuiItem(item); };
    callbacks.useGuiPartySkill = [this](PartySkill skill) { return useGuiPartySkill(skill); };
    input.setQuitHandler([this] { return menus.quitConfirm(); });
    input.tasks().setFrameHandler([this] { frame(); });
}

void GuiSession::frame()
{
    const auto now = SDL_GetTicks();
    const int location = view.state.control.location;
    // Decorative time keeps moving while gameplay waits in a modal. Scripted
    // backgrounds own their snapshots and must retain control of their frames.
    if ((location == 0 || location == 1) && !display.background)
    {
        if (now >= nextPalette)
        {
            if (location == 1 && preferences.sceneAnimationMode > 0) render.advanceSceneAnimation();
            else render.changeCol();
            nextPalette = now + 200;
            render.requestFrame();
        }
        if (location == 0 && preferences.worldAnimationEnabled > 0 && now >= nextCloud)
        {
            render.advanceClouds();
            nextCloud = now + 40;
            render.requestFrame();
        }
    }
    render.presentFrame();
}

SceneImage GuiRenderer::sceneImage() const
{
    auto image = captureSceneImage(view.state);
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
