#include "kys_runtime.h"
#include "kys_native_save.h"
#include "kys_game.h"
#include "kys_save_payload.h"
#include "rules/growth_state.h"
#include <cstdio>
#include <fstream>
#include <stdexcept>

GameSavePayload ReadNativeGameSave(const GameView& game, int slot)
{
    if (slot < 1 || slot > 20) throw std::runtime_error("Invalid native save slot");
    const auto offsets = ReadNativeRecordLayout(game);
    const int scenes = (offsets[3] - offsets[2]) / sizeof(TScene);
    const auto directory = std::filesystem::path(game.content.AppPath) / "save";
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
    imported->state.SEMIREAL = game.state.SEMIREAL;
    imported->state.EXP_RATE = game.state.EXP_RATE;
    imported->state.MAX_ADD_PRO = game.state.MAX_ADD_PRO;
    LoadR(*imported, slot);
    auto& state = imported->state;
    auto inBounds = [](int x, int y, int limit) { return x >= 0 && y >= 0 && x < limit && y < limit; };
    if (state.SavedSceneIndex < 0 || state.SavedSceneIndex > scenes || !inBounds(state.Mx, state.My, 480) ||
        (state.Where == 1 && !inBounds(state.Sx, state.Sy, 64)) || state.MFace < 0 || state.MFace > 3)
        throw std::runtime_error("Invalid native save location");
    for (int role : state.TeamList)
        if (role < -1 || role >= state.RoleCount) throw std::runtime_error("Invalid native save party");
    for (const auto& item : state.RItemList)
        if (item.Number < -1 || item.Number >= state.ItemCount || item.Amount < 0)
            throw std::runtime_error("Invalid native save inventory");
    state.Cx = state.Sx; state.Cy = state.Sy;
    state.SceneRolePic = game.content.BEGIN_WALKPIC;
    return CaptureGameSnapshot(*imported, true);
}

std::array<int, 6> ReadNativeRecordLayout(const GameView& game)
{
    std::array<int, 6> offsets{};
    std::ifstream input(game.content.AppPath + "save/ranger.idx", std::ios::binary);
    input.read(reinterpret_cast<char*>(offsets.data()), sizeof(offsets));
    if (!input || offsets[0] != 36 + game.content.MAX_ITEM_AMOUNT * sizeof(TItemList))
        throw std::runtime_error("Invalid ranger.idx inventory header");
    for (int i = 0; i < 5; ++i)
    {
        int length = offsets[i + 1] - offsets[i];
        if (length < 0 || length % RecordStrides[i] || length / RecordStrides[i] > RecordCapacities[i])
            throw std::runtime_error("Invalid ranger.idx section sizes");
    }
    return offsets;
}

void LoadR(GameRuntime& game, int num)
{
    game.state.scriptContinuation = {};
    game.state.characterCreation.reset();
    game.state.sceneEntry.reset();
    game.state.battleControl.reset();
    game.state.battleOperation.reset();
    game.state.battleAttack.reset();
    game.state.campaignStarted = num != 0;
    std::string filename = (num == 0) ? "ranger" : ("r" + std::to_string(num));
    auto offsets = ReadNativeRecordLayout(game);
    game.state.RoleCount = (offsets[1] - offsets[0]) / sizeof(TRole);
    game.state.ItemCount = (offsets[2] - offsets[1]) / sizeof(TItem);
    game.state.SceneAmount = (offsets[3] - offsets[2]) / sizeof(TScene);
    game.state.MagicCount = (offsets[4] - offsets[3]) / sizeof(TMagic);
    auto [RoleOffset, ItemOffset, SceneOffset, MagicOffset, WeiShopOffset, length] = offsets;
    FILE* grp = fopen((game.content.AppPath + "save/" + filename + ".grp").c_str(), "rb");
    if (!grp) throw std::runtime_error("Cannot open native save: " + filename);

    fseek(grp, 0, SEEK_SET);

    // 读取主角位置和状态
    fread(&game.state.InShip, 2, 1, grp);
    fread(&game.state.SavedSceneIndex, 2, 1, grp);
    fread(&game.state.My, 2, 1, grp);
    fread(&game.state.Mx, 2, 1, grp);
    fread(&game.state.Sy, 2, 1, grp);
    fread(&game.state.Sx, 2, 1, grp);
    fread(&game.state.MFace, 2, 1, grp);
    fread(&game.state.ShipX, 2, 1, grp);
    fread(&game.state.ShipY, 2, 1, grp);
    fread(&game.state.ShipX1, 2, 1, grp);
    fread(&game.state.ShipY1, 2, 1, grp);
    fread(&game.state.ShipFace, 2, 1, grp);
    fread(game.state.TeamList, 2, 6, grp);

    // 物品列表
    game.state.RItemList.resize(game.content.MAX_ITEM_AMOUNT);
    for (int i = 0; i < game.content.MAX_ITEM_AMOUNT; i++)
    {
        game.state.RItemList[i].Number = -1;
        game.state.RItemList[i].Amount = 0;
    }
    fread(game.state.RItemList.data(), sizeof(TItemList), game.content.MAX_ITEM_AMOUNT, grp);

    // 读取游戏数据
    fread(&game.state.Rrole[0], 1, ItemOffset - RoleOffset, grp);
    fread(&game.state.Ritem[0], 1, SceneOffset - ItemOffset, grp);
    fread(&game.state.Rscene[0], 1, MagicOffset - SceneOffset, grp);
    fread(&game.state.Rmagic[0], 1, WeiShopOffset - MagicOffset, grp);
    fread(&game.state.RShop[0], 1, length - WeiShopOffset, grp);
    fclose(grp);

    // 初始化世界地图入口
    rules::growth::PrepareLoadedRoles(game, { game.state.Rrole, size_t(ItemOffset - RoleOffset) / sizeof(TRole) });
    game.state.SceneAmount = (MagicOffset - SceneOffset) / sizeof(TScene);
    RebuildWorldEntrances(game);

    // 恢复游戏状态
    if (game.state.SavedSceneIndex > 0)
    {
        game.state.CurScene = game.state.SavedSceneIndex - 1;
        game.state.Where = 1;
    }
    else
    {
        game.state.CurScene = -1;
        game.state.Where = 0;
    }

    // 读取场景地形数据
    std::string sfilename = (num == 0) ? "allsin" : ("s" + std::to_string(num));
    grp = fopen((game.content.AppPath + "save/" + sfilename + ".grp").c_str(), "rb");
    if (grp)
    {
        fread(&game.state.SData[0][0][0][0], 2, game.state.SceneAmount * 64 * 64 * 6, grp);
        fclose(grp);
    }

    // 读取NPC/对象数据
    std::string dfilename = (num == 0) ? "alldef" : ("d" + std::to_string(num));
    grp = fopen((game.content.AppPath + "save/" + dfilename + ".grp").c_str(), "rb");
    if (grp)
    {
        fread(&game.state.DData[0][0][0], 2, game.state.SceneAmount * 200 * 11, grp);
        fclose(grp);
    }
}

void SaveR(GameRuntime& game, int num)
{
    std::string filename = (num == 0) ? "ranger" : ("r" + std::to_string(num));

    std::string idxpath = game.content.AppPath + "save/ranger.idx";
    FILE* idx = fopen(idxpath.c_str(), "rb");
    if (!idx)
    {
        return;
    }

    int RoleOffset, ItemOffset, SceneOffset, MagicOffset, WeiShopOffset, length;
    fread(&RoleOffset, 4, 1, idx);
    fread(&ItemOffset, 4, 1, idx);
    fread(&SceneOffset, 4, 1, idx);
    fread(&MagicOffset, 4, 1, idx);
    fread(&WeiShopOffset, 4, 1, idx);
    fread(&length, 4, 1, idx);
    fclose(idx);

    std::string grppath = game.content.AppPath + "save/" + filename + ".grp";
    FILE* grp = fopen(grppath.c_str(), "wb");
    if (!grp)
    {
        return;
    }

    // 写入主角位置和状态
    fwrite(&game.state.InShip, 2, 1, grp);

    int16_t savedIdx = 0;
    if (game.state.Where == 1)
    {
        savedIdx = (int16_t)(game.state.CurScene + 1);
    }
    else
    {
        savedIdx = 0;
    }
    fwrite(&savedIdx, 2, 1, grp);
    fwrite(&game.state.My, 2, 1, grp);
    fwrite(&game.state.Mx, 2, 1, grp);
    fwrite(&game.state.Sy, 2, 1, grp);
    fwrite(&game.state.Sx, 2, 1, grp);
    fwrite(&game.state.MFace, 2, 1, grp);
    fwrite(&game.state.ShipX, 2, 1, grp);
    fwrite(&game.state.ShipY, 2, 1, grp);
    fwrite(&game.state.ShipX1, 2, 1, grp);
    fwrite(&game.state.ShipY1, 2, 1, grp);
    fwrite(&game.state.ShipFace, 2, 1, grp);
    fwrite(game.state.TeamList, 2, 6, grp);

    // 物品列表
    fwrite(game.state.RItemList.data(), sizeof(TItemList), game.content.MAX_ITEM_AMOUNT, grp);

    // 写入游戏数据
    fwrite(&game.state.Rrole[0], 1, ItemOffset - RoleOffset, grp);
    fwrite(&game.state.Ritem[0], 1, SceneOffset - ItemOffset, grp);
    fwrite(&game.state.Rscene[0], 1, MagicOffset - SceneOffset, grp);
    fwrite(&game.state.Rmagic[0], 1, WeiShopOffset - MagicOffset, grp);
    fwrite(&game.state.RShop[0], 1, length - WeiShopOffset, grp);
    fclose(grp);

    // 保存场景地形数据
    int sceneAmt = (MagicOffset - SceneOffset) / (int)sizeof(TScene);
    std::string sfilename = (num == 0) ? "allsin" : ("s" + std::to_string(num));
    grp = fopen((game.content.AppPath + "save/" + sfilename + ".grp").c_str(), "wb");
    if (grp)
    {
        fwrite(&game.state.SData[0][0][0][0], 2, sceneAmt * 64 * 64 * 6, grp);
        fclose(grp);
    }

    // 保存NPC/对象数据
    std::string dfilename = (num == 0) ? "alldef" : ("d" + std::to_string(num));
    grp = fopen((game.content.AppPath + "save/" + dfilename + ".grp").c_str(), "wb");
    if (grp)
    {
        fwrite(&game.state.DData[0][0][0], 2, sceneAmt * 200 * 11, grp);
        fclose(grp);
    }
}
