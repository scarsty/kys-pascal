#pragma once

#include "kys_presentation_events.h"

namespace kysppc
{
struct SceneStateView;

std::unique_ptr<const SceneImage> captureSceneImage(SceneStateView state);

} // namespace kysppc
