#pragma once

#include "kys_continuation.h"

namespace kysppc
{
struct GameState;
std::shared_ptr<const SceneImage> captureSceneImage(const GameState& state);

} // namespace kysppc
