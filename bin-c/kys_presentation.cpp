#include "kys_state.h"
#include "kys_presentation.h"
#include <cstring>

std::shared_ptr<const SceneImage> CaptureSceneImage(const GameState& state)
{
    auto result = std::make_shared<SceneImage>();
    auto& image = *result;
    image.scene = state.CurScene;
    image.x = state.Sx; image.y = state.Sy;
    image.cameraX = state.Cx; image.cameraY = state.Cy;
    image.face = state.SFace; image.step = state.SStep;
    image.picture = state.SceneRolePic; image.event = state.CurEvent;
    if (image.scene >= 0 && image.scene < state.SceneAmount)
    {
        std::memcpy(image.tiles, state.SData[image.scene], sizeof(image.tiles));
        std::memcpy(image.objects, state.DData[image.scene], sizeof(image.objects));
    }
    return result;
}
