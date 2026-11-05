#include "kys_runtime.h"
#include "kys_save_payload.h"
#include "kys_rules.h"
#include "rules/growth_state.h"
#include <array>
#include <fstream>
#include <span>
#include <stdexcept>

namespace kysppc
{

GameSavePayload readLegacyGameSave(const GameView& game, const std::filesystem::path& path,
    uint64_t legacyIdentity, bool allowLegacy)
{
    auto require = [](bool valid, const char* message) { if (!valid) throw std::runtime_error(message); };
    std::ifstream input(path, std::ios::binary);
    auto bytes = [&](void* data, size_t size) {
        input.read(static_cast<char*>(data), size);
        require(input.good(), "Legacy checkpoint read failed");
    };
    std::array<uint64_t, 3> header{};
    bytes(header.data(), sizeof(header));
    require(header[0] == 0x3150414e5353594bull && header[1] >= 1 && header[1] <= 5, "Legacy checkpoint format differs");
    require(header[1] >= static_cast<uint64_t>(battleRules(game).minimumCheckpointVersion()),
        "Selected combat rules require a newer checkpoint with complete runtime state");
    if (header[1] < 3)
        require(allowLegacy && header[2] == legacyIdentity,
            "Legacy checkpoint omits world/list fingerprints; explicitly allow import and verify source files");
    else require(header[2] == game.content.identity, "Checkpoint content fingerprint differs");

    // Versions 1..5 stored only idle campaign fields. Omitted configuration
    // comes from the selected content; no suspended operation is imported.
    auto imported = std::make_unique<GameRuntime>();
    imported->content = game.content;
    imported->state = game.state;
    auto& s = imported->state;
    s.scriptContinuation = {};
    s.characterCreation.reset();
    s.sceneEntry.reset();
    s.battleControl.reset();
    s.battleOperation.reset();
    s.battleAttack.reset();
    uint64_t checksum = 14695981039346656037ull;
    auto block = [&](auto values) {
        uint64_t count = 0;
        bytes(&count, sizeof(count));
        require(count == values.size(), "Legacy checkpoint section size differs");
        bytes(values.data(), values.size_bytes());
        const auto* data = reinterpret_cast<const unsigned char*>(values.data());
        for (size_t i = 0; i < values.size_bytes(); ++i) { checksum ^= data[i]; checksum *= 1099511628211ull; }
    };
    block(std::span(s.roles));
    block(std::span(s.items));
    block(std::span(s.scenes));
    block(std::span(s.magics));
    block(std::span(s.shops));
    block(std::span(s.inventory));
    block(std::span(&s.sceneTiles[0][0][0][0], sizeof(s.sceneTiles) / sizeof(int16_t)));
    block(std::span(&s.sceneEvents[0][0][0], sizeof(s.sceneEvents) / sizeof(int16_t)));
    block(std::span(s.x50));
    block(std::span(s.teamList));
    std::array<int, 20> location{};
    block(std::span(location));
    s.location = location[0]; s.currentScene = location[1]; s.sceneX = location[2]; s.sceneY = location[3]; s.sceneFacing = location[4];
    s.worldX = location[5]; s.worldY = location[6]; s.worldFacing = location[7]; s.inShip = location[8];
    s.shipX = location[9]; s.shipY = location[10]; s.shipX1 = location[11]; s.shipY1 = location[12]; s.shipFace = location[13];
    s.currentEvent = location[14]; s.currentItem = location[15]; s.cameraX = location[16]; s.cameraY = location[17];
    s.savedSceneIndex = location[18]; s.sceneRolePic = location[19];
    bytes(&s.gameRandomState, sizeof(s.gameRandomState));
    checksum ^= s.gameRandomState;
    std::array<int, 2> jump{-1, -1};
    if (header[1] >= 2) block(std::span(jump));
    s.sceneJumpGuardX = jump[0]; s.sceneJumpGuardY = jump[1];
    bool legacyLineage = header[1] < 3;
    if (header[1] >= 3)
    {
        uint64_t lineage = 0;
        bytes(&lineage, sizeof(lineage));
        require(lineage <= 1, "Invalid legacy checkpoint lineage");
        checksum ^= lineage;
        legacyLineage = lineage != 0;
    }
    s.ruleRuntime = {};
    if (header[1] >= 4)
    {
        bytes(&s.ruleRuntime.magicCostTier, sizeof(s.ruleRuntime.magicCostTier));
        require(s.ruleRuntime.magicCostTier >= 0 && s.ruleRuntime.magicCostTier <= 10, "Invalid legacy rule state");
        checksum ^= static_cast<uint32_t>(s.ruleRuntime.magicCostTier);
    }
    if (header[1] >= 5)
    {
        std::array<int, 8> script{};
        block(std::span(script));
        require(script[3] == s.sceneAmount && script[4] == s.roleCount && script[5] == s.itemCount && script[6] == s.magicCount,
            "Legacy checkpoint record counts differ");
        s.needRefreshScene = script[0]; s.exitSceneMusicNum = script[1]; s.sceneStep = script[2]; s.semiRealTime = script[7];
    }
    uint64_t stored = 0;
    bytes(&stored, sizeof(stored));
    require(checksum == stored && input.peek() == std::char_traits<char>::eof(), "Legacy checkpoint checksum or length differs");
    if (hasConfigurableGrowth(*imported)) rules::growth::prepareLoadedRoles(*imported, {s.roles, std::size(s.roles)});
    return captureGameSnapshot(*imported, legacyLineage);
}

} // namespace kysppc
