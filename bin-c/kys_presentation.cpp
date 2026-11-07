#include "kys_view.h"
#include "kys_presentation.h"
#include <cstring>

namespace kysppc
{

std::unique_ptr<const SceneImage> captureSceneImage(const GameStateView& state)
{
    auto result = std::make_unique<SceneImage>();
    auto& image = *result;
    image.scene = state.currentScene;
    image.x = state.sceneX; image.y = state.sceneY;
    image.cameraX = state.cameraX; image.cameraY = state.cameraY;
    image.face = state.sceneFacing; image.step = state.sceneStep;
    image.picture = state.sceneRolePic; image.event = state.currentEvent;
    if (image.scene >= 0 && image.scene < state.sceneAmount)
    {
        std::memcpy(image.tiles, state.sceneTiles[image.scene], sizeof(image.tiles));
        std::memcpy(image.objects, state.sceneEvents[image.scene], sizeof(image.objects));
    }
    return result;
}

} // namespace kysppc
