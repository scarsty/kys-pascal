#include "kys_gui_context.h"
#include "kys_presentation.h"

namespace kysppc
{

GuiRenderer::GuiRenderer(GameView source, GuiAnimationState& clock) : view(source), animation(clock) {}
GuiRenderer::~GuiRenderer() = default;
SceneImage GuiContext::sceneImage() const { return render.sceneImage(); }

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
