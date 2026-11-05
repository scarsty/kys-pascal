#include "kys_runtime.h"
#include "kys_native_save.h"
#include "kys_game.h"
#include "kys_save_payload.h"
#include "rules/growth_state.h"
#include <cstdio>
#include <fstream>
#include <stdexcept>

namespace kysppc
{

GameSavePayload readNativeGameSave(const GameView& game, int slot)
{
    if (slot < 1 || slot > 20) throw std::runtime_error("Invalid native save slot");
    const auto offsets = readNativeRecordLayout(game);
    const int scenes = (offsets[3] - offsets[2]) / sizeof(TScene);
    const auto directory = std::filesystem::path(game.content.appPath) / "save";
    for (const auto& [prefix, size] : std::initializer_list<std::pair<const char*, uintmax_t>>{
             {"r", static_cast<uintmax_t>(offsets[5])}, {"s", static_cast<uintmax_t>(scenes) * 49152},
             {"d", static_cast<uintmax_t>(scenes) * 4400}})
    {
        const auto path = directory / (prefix + std::to_string(slot) + ".grp");
        if (!std::filesystem::is_regular_file(path) || std::filesystem::file_size(path) != size)
            throw std::runtime_error("Missing or incomplete native save: " + path.filename().string());
    }
    auto imported = std::make_unique<GameRuntime>();
    imported->content = game.content;
    imported->state.ruleConfig = game.state.ruleConfig;
    imported->state.semiRealTime = game.state.semiRealTime;
    imported->state.expRate = game.state.expRate;
    imported->state.maxAddPro = game.state.maxAddPro;
    loadR(*imported, slot);
    auto& state = imported->state;
    auto inBounds = [](int x, int y, int limit) { return x >= 0 && y >= 0 && x < limit && y < limit; };
    if (state.savedSceneIndex < 0 || state.savedSceneIndex > scenes || !inBounds(state.worldX, state.worldY, 480) ||
        (state.location == 1 && !inBounds(state.sceneX, state.sceneY, 64)) || state.worldFacing < 0 || state.worldFacing > 3)
        throw std::runtime_error("Invalid native save location");
    for (int role : state.teamList)
        if (role < -1 || role >= state.roleCount) throw std::runtime_error("Invalid native save party");
    for (const auto& item : state.inventory)
        if (item.Number < -1 || item.Number >= state.itemCount || item.Amount < 0)
            throw std::runtime_error("Invalid native save inventory");
    state.cameraX = state.sceneX; state.cameraY = state.sceneY;
    state.sceneRolePic = game.content.beginWalkPic;
    return captureGameSnapshot(*imported, true);
}

std::array<int, 6> readNativeRecordLayout(const GameView& game)
{
    std::array<int, 6> offsets{};
    std::ifstream input(game.content.appPath + "save/ranger.idx", std::ios::binary);
    input.read(reinterpret_cast<char*>(offsets.data()), sizeof(offsets));
    if (!input || offsets[0] != 36 + game.content.maxItemAmount * sizeof(TItemList))
        throw std::runtime_error("Invalid ranger.idx inventory header");
    for (int i = 0; i < 5; ++i)
    {
        int length = offsets[i + 1] - offsets[i];
        if (length < 0 || length % RecordStrides[i] || length / RecordStrides[i] > RecordCapacities[i])
            throw std::runtime_error("Invalid ranger.idx section sizes");
    }
    return offsets;
}

void loadR(GameRuntime& game, int num)
{
    game.state.scriptContinuation = {};
    game.state.characterCreation.reset();
    game.state.sceneEntry.reset();
    game.state.battleControl.reset();
    game.state.battleOperation.reset();
    game.state.battleAttack.reset();
    game.state.campaignStarted = num != 0;
    std::string filename = (num == 0) ? "ranger" : ("r" + std::to_string(num));
    auto offsets = readNativeRecordLayout(game);
    game.state.roleCount = (offsets[1] - offsets[0]) / sizeof(TRole);
    game.state.itemCount = (offsets[2] - offsets[1]) / sizeof(TItem);
    game.state.sceneAmount = (offsets[3] - offsets[2]) / sizeof(TScene);
    game.state.magicCount = (offsets[4] - offsets[3]) / sizeof(TMagic);
    auto [roleOffset, ItemOffset, SceneOffset, MagicOffset, WeiShopOffset, length] = offsets;
    FILE* grp = fopen((game.content.appPath + "save/" + filename + ".grp").c_str(), "rb");
    if (!grp) throw std::runtime_error("Cannot open native save: " + filename);

    fseek(grp, 0, SEEK_SET);

    // 读取主角位置和状态
    fread(&game.state.inShip, 2, 1, grp);
    fread(&game.state.savedSceneIndex, 2, 1, grp);
    fread(&game.state.worldY, 2, 1, grp);
    fread(&game.state.worldX, 2, 1, grp);
    fread(&game.state.sceneY, 2, 1, grp);
    fread(&game.state.sceneX, 2, 1, grp);
    fread(&game.state.worldFacing, 2, 1, grp);
    fread(&game.state.shipX, 2, 1, grp);
    fread(&game.state.shipY, 2, 1, grp);
    fread(&game.state.shipX1, 2, 1, grp);
    fread(&game.state.shipY1, 2, 1, grp);
    fread(&game.state.shipFace, 2, 1, grp);
    fread(game.state.teamList, 2, 6, grp);

    // 物品列表
    game.state.inventory.resize(game.content.maxItemAmount);
    for (int i = 0; i < game.content.maxItemAmount; i++)
    {
        game.state.inventory[i].Number = -1;
        game.state.inventory[i].Amount = 0;
    }
    fread(game.state.inventory.data(), sizeof(TItemList), game.content.maxItemAmount, grp);

    // 读取游戏数据
    fread(&game.state.roles[0], 1, ItemOffset - roleOffset, grp);
    fread(&game.state.items[0], 1, SceneOffset - ItemOffset, grp);
    fread(&game.state.scenes[0], 1, MagicOffset - SceneOffset, grp);
    fread(&game.state.magics[0], 1, WeiShopOffset - MagicOffset, grp);
    fread(&game.state.shops[0], 1, length - WeiShopOffset, grp);
    fclose(grp);

    // 初始化世界地图入口
    rules::growth::prepareLoadedRoles(game, { game.state.roles, size_t(ItemOffset - roleOffset) / sizeof(TRole) });
    game.state.sceneAmount = (MagicOffset - SceneOffset) / sizeof(TScene);
    rebuildWorldEntrances(game);

    // 恢复游戏状态
    if (game.state.savedSceneIndex > 0)
    {
        game.state.currentScene = game.state.savedSceneIndex - 1;
        game.state.location = 1;
    }
    else
    {
        game.state.currentScene = -1;
        game.state.location = 0;
    }

    // 读取场景地形数据
    std::string sfilename = (num == 0) ? "allsin" : ("s" + std::to_string(num));
    grp = fopen((game.content.appPath + "save/" + sfilename + ".grp").c_str(), "rb");
    if (grp)
    {
        fread(&game.state.sceneTiles[0][0][0][0], 2, game.state.sceneAmount * 64 * 64 * 6, grp);
        fclose(grp);
    }

    // 读取NPC/对象数据
    std::string dfilename = (num == 0) ? "alldef" : ("d" + std::to_string(num));
    grp = fopen((game.content.appPath + "save/" + dfilename + ".grp").c_str(), "rb");
    if (grp)
    {
        fread(&game.state.sceneEvents[0][0][0], 2, game.state.sceneAmount * 200 * 11, grp);
        fclose(grp);
    }
}

void saveR(GameRuntime& game, int num)
{
    std::string filename = (num == 0) ? "ranger" : ("r" + std::to_string(num));

    std::string idxpath = game.content.appPath + "save/ranger.idx";
    FILE* idx = fopen(idxpath.c_str(), "rb");
    if (!idx)
    {
        return;
    }

    int roleOffset, ItemOffset, SceneOffset, MagicOffset, WeiShopOffset, length;
    fread(&roleOffset, 4, 1, idx);
    fread(&ItemOffset, 4, 1, idx);
    fread(&SceneOffset, 4, 1, idx);
    fread(&MagicOffset, 4, 1, idx);
    fread(&WeiShopOffset, 4, 1, idx);
    fread(&length, 4, 1, idx);
    fclose(idx);

    std::string grppath = game.content.appPath + "save/" + filename + ".grp";
    FILE* grp = fopen(grppath.c_str(), "wb");
    if (!grp)
    {
        return;
    }

    // 写入主角位置和状态
    fwrite(&game.state.inShip, 2, 1, grp);

    int16_t savedIdx = 0;
    if (game.state.location == 1)
    {
        savedIdx = (int16_t)(game.state.currentScene + 1);
    }
    else
    {
        savedIdx = 0;
    }
    fwrite(&savedIdx, 2, 1, grp);
    fwrite(&game.state.worldY, 2, 1, grp);
    fwrite(&game.state.worldX, 2, 1, grp);
    fwrite(&game.state.sceneY, 2, 1, grp);
    fwrite(&game.state.sceneX, 2, 1, grp);
    fwrite(&game.state.worldFacing, 2, 1, grp);
    fwrite(&game.state.shipX, 2, 1, grp);
    fwrite(&game.state.shipY, 2, 1, grp);
    fwrite(&game.state.shipX1, 2, 1, grp);
    fwrite(&game.state.shipY1, 2, 1, grp);
    fwrite(&game.state.shipFace, 2, 1, grp);
    fwrite(game.state.teamList, 2, 6, grp);

    // 物品列表
    fwrite(game.state.inventory.data(), sizeof(TItemList), game.content.maxItemAmount, grp);

    // 写入游戏数据
    fwrite(&game.state.roles[0], 1, ItemOffset - roleOffset, grp);
    fwrite(&game.state.items[0], 1, SceneOffset - ItemOffset, grp);
    fwrite(&game.state.scenes[0], 1, MagicOffset - SceneOffset, grp);
    fwrite(&game.state.magics[0], 1, WeiShopOffset - MagicOffset, grp);
    fwrite(&game.state.shops[0], 1, length - WeiShopOffset, grp);
    fclose(grp);

    // 保存场景地形数据
    int sceneAmt = (MagicOffset - SceneOffset) / (int)sizeof(TScene);
    std::string sfilename = (num == 0) ? "allsin" : ("s" + std::to_string(num));
    grp = fopen((game.content.appPath + "save/" + sfilename + ".grp").c_str(), "wb");
    if (grp)
    {
        fwrite(&game.state.sceneTiles[0][0][0][0], 2, sceneAmt * 64 * 64 * 6, grp);
        fclose(grp);
    }

    // 保存NPC/对象数据
    std::string dfilename = (num == 0) ? "alldef" : ("d" + std::to_string(num));
    grp = fopen((game.content.appPath + "save/" + dfilename + ".grp").c_str(), "wb");
    if (grp)
    {
        fwrite(&game.state.sceneEvents[0][0][0], 2, sceneAmt * 200 * 11, grp);
        fclose(grp);
    }
}

} // namespace kysppc
