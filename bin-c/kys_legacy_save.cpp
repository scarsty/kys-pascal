#include "kys_runtime.h"
#include "kys_save_payload.h"
#include "kys_rules.h"
#include "rules/growth_state.h"
#include <array>
#include <fstream>
#include <span>
#include <stdexcept>

GameSavePayload ReadLegacyGameSave(const GameRuntime& game, const std::filesystem::path& path,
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
    require(header[1] >= static_cast<uint64_t>(BattleRules(game).minimumCheckpointVersion()),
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
    block(std::span(s.Rrole));
    block(std::span(s.Ritem));
    block(std::span(s.Rscene));
    block(std::span(s.Rmagic));
    block(std::span(s.RShop));
    block(std::span(s.RItemList));
    block(std::span(&s.SData[0][0][0][0], sizeof(s.SData) / sizeof(int16_t)));
    block(std::span(&s.DData[0][0][0], sizeof(s.DData) / sizeof(int16_t)));
    block(std::span(s.x50));
    block(std::span(s.TeamList));
    std::array<int, 20> location{};
    block(std::span(location));
    s.Where = location[0]; s.CurScene = location[1]; s.Sx = location[2]; s.Sy = location[3]; s.SFace = location[4];
    s.Mx = location[5]; s.My = location[6]; s.MFace = location[7]; s.InShip = location[8];
    s.ShipX = location[9]; s.ShipY = location[10]; s.ShipX1 = location[11]; s.ShipY1 = location[12]; s.ShipFace = location[13];
    s.CurEvent = location[14]; s.CurItem = location[15]; s.Cx = location[16]; s.Cy = location[17];
    s.SavedSceneIndex = location[18]; s.SceneRolePic = location[19];
    bytes(&s.GameRandomState, sizeof(s.GameRandomState));
    checksum ^= s.GameRandomState;
    std::array<int, 2> jump{-1, -1};
    if (header[1] >= 2) block(std::span(jump));
    s.SceneJumpGuardX = jump[0]; s.SceneJumpGuardY = jump[1];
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
        require(script[3] == s.SceneAmount && script[4] == s.RoleCount && script[5] == s.ItemCount && script[6] == s.MagicCount,
            "Legacy checkpoint record counts differ");
        s.NeedRefreshScene = script[0]; s.ExitSceneMusicNum = script[1]; s.SStep = script[2]; s.SEMIREAL = script[7];
    }
    uint64_t stored = 0;
    bytes(&stored, sizeof(stored));
    require(checksum == stored && input.peek() == std::char_traits<char>::eof(), "Legacy checkpoint checksum or length differs");
    if (HasConfigurableGrowth(*imported)) rules::growth::PrepareLoadedRoles(*imported, {s.Rrole, std::size(s.Rrole)});
    return CaptureGameSnapshot(*imported, legacyLineage);
}
