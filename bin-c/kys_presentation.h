#pragma once

#include "kys_presentation_events.h"

namespace kysppc
{
struct GameStateView;
std::unique_ptr<const SceneImage> captureSceneImage(const GameStateView& state);

} // namespace kysppc
