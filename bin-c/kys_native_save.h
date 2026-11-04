#pragma once

#include <array>
struct GameRuntime;

// Native record files are compatibility codecs. Their format has no complete
// gameplay RNG or suspended operation; current saves use GameSavePayload.
std::array<int, 6> ReadNativeRecordLayout(const GameRuntime& game);
void LoadR(GameRuntime& game, int slot);
void SaveR(GameRuntime& game, int slot);
