#pragma once

#include <array>

namespace kysppc
{
struct GameView;
struct GameRuntime;
struct GameContent;
struct GameSavePayload;

// Native record files are compatibility codecs. Their format has no complete
// gameplay RNG or suspended operation; current saves use GameSavePayload.
std::array<int, 6> readNativeRecordLayout(const GameContent& content);
void loadR(GameRuntime& game, int slot);
void saveR(GameRuntime& game, int slot);
// Import a complete legacy r/s/d slot into an isolated owned-state payload.
// Omitted transient/script/battle state starts empty; gameplay RNG starts at 1.
GameSavePayload readNativeGameSave(const GameView& game, int slot);

} // namespace kysppc
