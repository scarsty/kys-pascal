#pragma once
// Shared explicit idle checkpoint state. Native file compatibility
// is confined to the codec; restored state always uses the current controllers.
#include "kys_type.h"
#include "kys_game.h"
#include "kys_rules.h"
#include "rules/growth_state.h"
#include <algorithm>
#include <array>
#include <cstring>
#include <filesystem>
#include <fstream>
#include <stdexcept>

struct GameState
{
    static void require(bool condition, const std::string &reason)
    {
        if (!condition) throw std::runtime_error(reason);
    }
    bool legacyLineage{};
    uint64_t sourceVersion = 5;
    std::vector<TRole> roles{std::begin(Rrole), std::end(Rrole)};
    std::vector<TItem> items{std::begin(Ritem), std::end(Ritem)};
    std::vector<TScene> scenes{std::begin(Rscene), std::end(Rscene)};
    std::vector<TMagic> magics{std::begin(Rmagic), std::end(Rmagic)};
    std::vector<TShop> shops{std::begin(RShop), std::end(RShop)};
    std::vector<TItemList> inventory = RItemList;
    std::vector<int16_t> terrain, events, variables;
    std::array<int16_t, 6> team;
    struct Location
    {
        int where = 0;
        int scene = 0;
        int sceneX = 0;
        int sceneY = 0;
        int sceneFace = 0;
        int worldX = 0;
        int worldY = 0;
        int worldFace = 0;
        int inShip = 0;
        int shipX = 0;
        int shipY = 0;
        int shipX1 = 0;
        int shipY1 = 0;
        int shipFace = 0;
        int event = 0;
        int item = 0;
        int cameraX = 0;
        int cameraY = 0;
        int savedScene = 0;
        int rolePicture = 0;
        std::array<int, 20> encode() const
        {
            return {where, scene,  sceneX, sceneY,   sceneFace, worldX, worldY,  worldFace, inShip,     shipX,
                    shipY, shipX1, shipY1, shipFace, event,     item,   cameraX, cameraY,   savedScene, rolePicture};
        }
        void decode(const std::array<int, 20> &values)
        {
            where = values[0];
            scene = values[1];
            sceneX = values[2];
            sceneY = values[3];
            sceneFace = values[4];
            worldX = values[5];
            worldY = values[6];
            worldFace = values[7];
            inShip = values[8];
            shipX = values[9];
            shipY = values[10];
            shipX1 = values[11];
            shipY1 = values[12];
            shipFace = values[13];
            event = values[14];
            item = values[15];
            cameraX = values[16];
            cameraY = values[17];
            savedScene = values[18];
            rolePicture = values[19];
        }
    } location;
    std::array<int, 2> jumpGuard{SceneJumpGuardX, SceneJumpGuardY};
    struct ScriptState
    {
        int needsRefresh = NeedRefreshScene;
        int exitMusic = ExitSceneMusicNum;
        int step = SStep;
        int sceneCount = SceneAmount;
        int roleCount = RoleCount;
        int itemCount = ItemCount;
        int magicCount = MagicCount;
        int scheduler = SEMIREAL;
        std::array<int, 8> encode() const
        {
            return {needsRefresh, exitMusic, step, sceneCount, roleCount, itemCount, magicCount, scheduler};
        }
        void decode(const std::array<int, 8> &values)
        {
            needsRefresh = values[0];
            exitMusic = values[1];
            step = values[2];
            sceneCount = values[3];
            roleCount = values[4];
            itemCount = values[5];
            magicCount = values[6];
            scheduler = values[7];
        }
    } script;

    std::array<TBattleRole, 200> battleRoles;
    std::vector<int16_t> battleField;
    TWarData war = WarSta;
    struct BattleState
    {
        int count = BRoleAmount;
        int x = Bx;
        int y = By;
        int aimX = Ax;
        int aimY = Ay;
        int result = BattleResult;
        int round = BattleRound;
        int number = CurrentBattle;
    } battle;
    unsigned rng = GameRandomState;
    int32_t ruleCostTier = CaptureRuleState().magicCostTier;

    GameState()
    {
        auto copy = [](auto &to, auto &from) {
            to.resize(sizeof(from) / sizeof(int16_t));
            std::memcpy(to.data(), &from, sizeof(from));
        };
        copy(battleField, BField);
        std::copy(std::begin(Brole), std::end(Brole), battleRoles.begin());
        copy(terrain, SData);
        copy(events, DData);
        copy(variables, x50);
        std::copy(std::begin(TeamList), std::end(TeamList), team.begin());
        location = {Where, CurScene, Sx,     Sy,       SFace,    Mx,      My, MFace, InShip,          ShipX,
                    ShipY, ShipX1,   ShipY1, ShipFace, CurEvent, CurItem, Cx, Cy,    SavedSceneIndex, SceneRolePic};
    }

    void restore(bool importGrowth = false) const
    {
        if (importGrowth && HasConfigurableGrowth())
        {
            auto importedRoles = roles;
            rules::growth::PrepareLoadedRoles(importedRoles);
            std::copy(importedRoles.begin(), importedRoles.end(), Rrole);
        }
        else std::copy(roles.begin(), roles.end(), Rrole);
        std::copy(items.begin(), items.end(), Ritem);
        std::copy(scenes.begin(), scenes.end(), Rscene);
        std::copy(magics.begin(), magics.end(), Rmagic);
        std::copy(shops.begin(), shops.end(), RShop);
        RItemList = inventory;
        std::memcpy(SData, terrain.data(), sizeof(SData));
        std::memcpy(DData, events.data(), sizeof(DData));
        std::memcpy(x50, variables.data(), sizeof(x50));
        std::copy(team.begin(), team.end(), TeamList);
        GameRandomState = rng;
        Where = location.where;
        CurScene = location.scene;
        Sx = location.sceneX;
        Sy = location.sceneY;
        SFace = location.sceneFace;
        Mx = location.worldX;
        My = location.worldY;
        MFace = location.worldFace;
        InShip = location.inShip;
        ShipX = location.shipX;
        ShipY = location.shipY;
        ShipX1 = location.shipX1;
        ShipY1 = location.shipY1;
        ShipFace = location.shipFace;
        CurEvent = location.event;
        CurItem = location.item;
        Cx = location.cameraX;
        Cy = location.cameraY;
        SavedSceneIndex = location.savedScene;
        SceneRolePic = location.rolePicture;
        SceneJumpGuardX = jumpGuard[0];
        SceneJumpGuardY = jumpGuard[1];
        RestoreRuleState({ruleCostTier});
        NeedRefreshScene = script.needsRefresh;
        ExitSceneMusicNum = script.exitMusic;
        SStep = script.step;
        SceneAmount = script.sceneCount;
        RebuildWorldEntrances();
        RoleCount = script.roleCount;
        ItemCount = script.itemCount;
        MagicCount = script.magicCount;
        SEMIREAL = script.scheduler;
        std::copy(battleRoles.begin(), battleRoles.end(), Brole);
        std::memcpy(BField, battleField.data(), sizeof(BField));
        WarSta = war;
        BRoleAmount = battle.count;
        Bx = battle.x;
        By = battle.y;
        Ax = battle.aimX;
        Ay = battle.aimY;
        BattleResult = battle.result;
        BattleRound = battle.round;
        CurrentBattle = battle.number;
    }

    void file(const std::filesystem::path &path, uint64_t identity, bool load, uint64_t legacyIdentity = 0, bool allowLegacy = false)
    {
        std::fstream stream(path, std::ios::binary | (load ? std::ios::in : std::ios::out | std::ios::trunc));
        require(stream.is_open(), "Cannot open checkpoint file");
        std::array<uint64_t, 3> header{0x3150414e5353594bull, 5, identity}, expected = header;
        auto bytes = [&](void *data, size_t length) {
            if (load)
            {
                stream.read(static_cast<char *>(data), length);
            }
            else
            {
                stream.write(static_cast<const char *>(data), length);
            }
            require(stream.good(), "Checkpoint read/write failed");
        };
        bytes(header.data(), sizeof(header));
        require(header[0] == expected[0] && header[1] >= 1 && header[1] <= 5, "Checkpoint format differs");
        sourceVersion = header[1];
        require(sourceVersion >= static_cast<uint64_t>(BattleRules().minimumCheckpointVersion()),
                "Selected combat rules require a newer checkpoint with complete runtime state");
        if (load && sourceVersion < 3)
        {
            require(allowLegacy, "Legacy checkpoint omits world/list fingerprints; verify its source files and restart with "
                                 "--allow-legacy-checkpoints to import explicitly");
            require(header[2] == legacyIdentity, "Legacy checkpoint mod fingerprint differs");
            legacyLineage = true;
        }
        else
        {
            require(header[2] == identity, "Checkpoint mod fingerprint differs");
        }
        uint64_t checksum = 14695981039346656037ull;
        auto block = [&](auto &values) {
            uint64_t size = values.size(), expectedSize = size;
            bytes(&size, sizeof(size));
            require(size == expectedSize, "Checkpoint section size mismatch");
            auto length = values.size() * sizeof(typename std::decay_t<decltype(values)>::value_type);
            bytes(values.data(), length);
            auto p = reinterpret_cast<const unsigned char *>(values.data());
            for (size_t i = 0; i < length; ++i)
            {
                checksum ^= p[i];
                checksum *= 1099511628211ull;
            }
        };
        block(roles);
        block(items);
        block(scenes);
        block(magics);
        block(shops);
        block(inventory);
        block(terrain);
        block(events);
        block(variables);
        block(team);
        auto positionFields = location.encode();
        block(positionFields);
        if (load) location.decode(positionFields);
        bytes(&rng, sizeof(rng));
        checksum ^= rng;
        if (header[1] >= 2)
        {
            block(jumpGuard);
        }
        else
        {
            jumpGuard = {-1, -1};
        }
        if (header[1] >= 3)
        {
            uint64_t lineage = legacyLineage ? 1 : 0;
            bytes(&lineage, sizeof(lineage));
            require(lineage <= 1, "Invalid checkpoint lineage");
            legacyLineage = lineage != 0;
            checksum ^= lineage;
        }
        if (header[1] >= 4)
        {
            bytes(&ruleCostTier, sizeof(ruleCostTier));
            require(ruleCostTier >= 0 && ruleCostTier <= 10, "Invalid rule runtime state");
            checksum ^= static_cast<uint32_t>(ruleCostTier);
        }
        else
        {
            ruleCostTier = 0;
        }
        if (header[1] >= 5)
        {
            auto fields = script.encode();
            block(fields);
            if (load)
            {
                script.decode(fields);
                require(script.sceneCount == SceneAmount && script.roleCount == RoleCount && script.itemCount == ItemCount &&
                            script.magicCount == MagicCount,
                        "Checkpoint record counts differ");
                require(script.step >= 0 && script.step < 7 && (script.scheduler == 0 || script.scheduler == 1),
                        "Invalid checkpoint script state");
            }
        }
        uint64_t stored = checksum;
        bytes(&stored, sizeof(stored));
        require(checksum == stored, "Checkpoint checksum mismatch");
        if (load)
        {
            require(stream.peek() == std::char_traits<char>::eof(), "Checkpoint has trailing bytes");
        }
    }
};
