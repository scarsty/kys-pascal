#pragma once
#include "kys_campaign_data.h"
#include <array>
#include <filesystem>
#include <memory>

namespace kysppc
{
struct GameContent;
struct GameView;
// Original packed header words, in on-disk order. Runtime RNG and suspended
// operations have no representation in these files.
struct PackedPosition
{
    int16_t inShip, savedSceneIndex, worldY, worldX, sceneY, sceneX, worldFacing;
    int16_t shipX, shipY, shipX1, shipY1, shipFace;
};
static_assert(sizeof(PackedPosition) == 24);
struct PackedCampaign
{
    PackedPosition position{};
    std::unique_ptr<CampaignData> records = std::make_unique<CampaignData>();
};
std::array<int, 6> readPackedRecordLayout(const GameContent& content);
std::array<std::filesystem::path, 3> packedSlotPaths(const std::filesystem::path& directory, int slot);
PackedCampaign readPackedCampaign(const GameContent& content, const CampaignData& settings,
    const std::filesystem::path& directory, int slot);
void writePackedCampaign(const GameView& game, const std::filesystem::path& directory, int slot);
} // namespace kysppc
