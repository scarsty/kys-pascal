#pragma once

#include <array>

namespace kysppc
{
struct GameView;
struct GameContent;
struct GameState;
struct GameSavePayload;

// Native record files are compatibility codecs. Their format has no complete
// gameplay RNG or suspended operation; current saves use GameSavePayload.
std::array<int, 6> readNativeRecordLayout(const GameContent& content);
void decodeNativeRecords(const GameContent& content, GameState& snapshot, int slot);
void saveR(const GameView& game, int slot);
// Import a complete legacy r/s/d slot into an isolated owned-state payload.
// Omitted transient/script/battle state starts empty; gameplay RNG starts at 1.
GameSavePayload readNativeGameSave(const GameView& game, int slot);

} // namespace kysppc
