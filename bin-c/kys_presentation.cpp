#include "kys_view.h"
#include "kys_presentation.h"
#include <cstring>

namespace kysppc
{

SceneImage captureSceneImage(SceneStateView state)
{
    SceneImage image;
    image.scene = state.exploration.currentScene;
    image.x = state.exploration.sceneX; image.y = state.exploration.sceneY;
    image.cameraX = state.exploration.cameraX; image.cameraY = state.exploration.cameraY;
    image.face = state.exploration.sceneFacing; image.step = state.exploration.sceneStep;
    image.picture = state.exploration.sceneRolePic; image.event = state.control.currentEvent;
    if (image.scene >= 0 && image.scene < state.campaign.sceneAmount)
    {
        std::memcpy(image.tiles, state.campaign.sceneTiles[image.scene], sizeof(image.tiles));
        std::memcpy(image.objects, state.campaign.sceneEvents[image.scene], sizeof(image.objects));
    }
    return image;
}

} // namespace kysppc
