#pragma once

#include "kys_continuation.h"
struct GameState;
std::shared_ptr<const SceneImage> CaptureSceneImage(const GameState& state);
