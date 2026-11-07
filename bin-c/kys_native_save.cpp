#include "kys_game_impl.h"
#include "kys_native_save.h"
#include "kys_game.h"
#include "kys_save_payload.h"
#include "rules/growth_state.h"
#include <cstdio>
#include <fstream>
#include <stdexcept>

namespace kysppc
{

void decodeNativeRecords(const GameContent& content, GameState& state, int num);

GameSavePayload readNativeGameSave(const GameView& game, int slot)
{
    if (slot < 1 || slot > 20) throw std::runtime_error("Invalid native save slot");
    const auto offsets = readNativeRecordLayout(game.content);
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
    auto imported = std::make_unique<GameState>();
    imported->ruleConfig = game.state.ruleConfig;
    imported->semiRealTime = game.state.semiRealTime;
    imported->expRate = game.state.expRate;
    imported->maxAddPro = game.state.maxAddPro;
    decodeNativeRecords(game.content, *imported, slot);
    auto& state = *imported;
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
    return {gameSaveVersion, game.content.identity, true, std::move(imported)};
}

std::array<int, 6> readNativeRecordLayout(const GameContent& content)
{
    std::array<int, 6> offsets{};
    std::ifstream input(content.appPath + "save/ranger.idx", std::ios::binary);
    input.read(reinterpret_cast<char*>(offsets.data()), sizeof(offsets));
    if (!input || offsets[0] != 36 + content.maxItemAmount * sizeof(TItemList))
        throw std::runtime_error("Invalid ranger.idx inventory header");
    for (int i = 0; i < 5; ++i)
    {
        int length = offsets[i + 1] - offsets[i];
        if (length < 0 || length % RecordStrides[i] || length / RecordStrides[i] > RecordCapacities[i])
            throw std::runtime_error("Invalid ranger.idx section sizes");
    }
    return offsets;
}

void decodeNativeRecords(const GameContent& content, GameState& state, int num)
{
    state.scriptContinuation = {};
    state.characterCreation.reset();
    state.sceneEntry.reset();
    state.battleControl.reset();
    state.battleOperation.reset();
    state.battleAttack.reset();
    state.campaignStarted = num != 0;
    std::string filename = (num == 0) ? "ranger" : ("r" + std::to_string(num));
    auto offsets = readNativeRecordLayout(content);
    state.roleCount = (offsets[1] - offsets[0]) / sizeof(TRole);
    state.itemCount = (offsets[2] - offsets[1]) / sizeof(TItem);
    state.sceneAmount = (offsets[3] - offsets[2]) / sizeof(TScene);
    state.magicCount = (offsets[4] - offsets[3]) / sizeof(TMagic);
    auto [roleOffset, ItemOffset, SceneOffset, MagicOffset, WeiShopOffset, length] = offsets;
    FILE* grp = fopen((content.appPath + "save/" + filename + ".grp").c_str(), "rb");
    if (!grp) throw std::runtime_error("Cannot open native save: " + filename);

    fseek(grp, 0, SEEK_SET);

    // 读取主角位置和状态
    fread(&state.inShip, 2, 1, grp);
    fread(&state.savedSceneIndex, 2, 1, grp);
    fread(&state.worldY, 2, 1, grp);
    fread(&state.worldX, 2, 1, grp);
    fread(&state.sceneY, 2, 1, grp);
    fread(&state.sceneX, 2, 1, grp);
    fread(&state.worldFacing, 2, 1, grp);
    fread(&state.shipX, 2, 1, grp);
    fread(&state.shipY, 2, 1, grp);
    fread(&state.shipX1, 2, 1, grp);
    fread(&state.shipY1, 2, 1, grp);
    fread(&state.shipFace, 2, 1, grp);
    fread(state.teamList, 2, 6, grp);

    // 物品列表
    state.inventory.resize(content.maxItemAmount);
    for (int i = 0; i < content.maxItemAmount; i++)
    {
        state.inventory[i].Number = -1;
        state.inventory[i].Amount = 0;
    }
    fread(state.inventory.data(), sizeof(TItemList), content.maxItemAmount, grp);

    // 读取游戏数据
    fread(&state.roles[0], 1, ItemOffset - roleOffset, grp);
    fread(&state.items[0], 1, SceneOffset - ItemOffset, grp);
    fread(&state.scenes[0], 1, MagicOffset - SceneOffset, grp);
    fread(&state.magics[0], 1, WeiShopOffset - MagicOffset, grp);
    fread(&state.shops[0], 1, length - WeiShopOffset, grp);
    fclose(grp);

    // Migrate growth metadata before the loaded records are used.
    rules::growth::prepareLoadedRoles(content, state, { state.roles, size_t(ItemOffset - roleOffset) / sizeof(TRole) });
    state.sceneAmount = (MagicOffset - SceneOffset) / sizeof(TScene);

    // 恢复游戏状态
    if (state.savedSceneIndex > 0)
    {
        state.currentScene = state.savedSceneIndex - 1;
        state.location = 1;
    }
    else
    {
        state.currentScene = -1;
        state.location = 0;
    }

    // 读取场景地形数据
    std::string sfilename = (num == 0) ? "allsin" : ("s" + std::to_string(num));
    grp = fopen((content.appPath + "save/" + sfilename + ".grp").c_str(), "rb");
    if (grp)
    {
        fread(&state.sceneTiles[0][0][0][0], 2, state.sceneAmount * 64 * 64 * 6, grp);
        fclose(grp);
    }

    // 读取NPC/对象数据
    std::string dfilename = (num == 0) ? "alldef" : ("d" + std::to_string(num));
    grp = fopen((content.appPath + "save/" + dfilename + ".grp").c_str(), "rb");
    if (grp)
    {
        fread(&state.sceneEvents[0][0][0], 2, state.sceneAmount * 200 * 11, grp);
        fclose(grp);
    }
}

void Game::loadNativeRecords(int num)
{
    auto& game = *runtime_;
    auto snapshot = captureState(game.state);
    decodeNativeRecords(game.content, *snapshot, num);
    restoreSnapshot(*snapshot);
    game.exploration.rebuildEntrances();
    game.battle.resetPresentationCache();
}

void saveR(const GameView& game, int num)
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
