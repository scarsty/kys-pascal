#pragma once

#include <array>
struct GameRuntime;
struct GameSavePayload;

// Native record files are compatibility codecs. Their format has no complete
// gameplay RNG or suspended operation; current saves use GameSavePayload.
std::array<int, 6> ReadNativeRecordLayout(const GameRuntime& game);
void LoadR(GameRuntime& game, int slot);
void SaveR(GameRuntime& game, int slot);
// Import a complete legacy r/s/d slot into an isolated owned-state payload.
// Omitted transient/script/battle state starts empty; gameplay RNG starts at 1.
GameSavePayload ReadNativeGameSave(const GameRuntime& game, int slot);
