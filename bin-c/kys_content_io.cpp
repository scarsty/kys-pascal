#include "kys_runtime.h"
#include "kys_content_io.h"
#include "kys_native_save.h"
#include "kys_rules.h"
#include "INIReader.h"
#include <cstdio>
#include <cstring>
#include <filesystem>
#include <fstream>
#include <stdexcept>
namespace fs = std::filesystem;

char* ReadFileToBuffer(char* p, const std::string& filename, int size, int malloc_flag)
{
    FILE* f = fopen(filename.c_str(), "rb");
    if (!f)
    {
        return p;
    }
    if (malloc_flag && !p)
    {
        fseek(f, 0, SEEK_END);
        int len = (int)ftell(f);
        fseek(f, 0, SEEK_SET);
        p = new char[len];
        fread(p, 1, len, f);
    }
    else
    {
        fread(p, 1, size, f);
    }
    fclose(f);
    return p;
}

void FreeFileBuffer(char*& p)
{
    delete[] p;
    p = nullptr;
}

template <class T>
static void ReadBinaryVector(GameRuntime& game, const std::string& path, std::vector<T>& data)
{
    FILE* file = fopen(path.c_str(), "rb");
    if (!file)
    {
        data.clear();
        return;
    }
    fseek(file, 0, SEEK_END);
    long bytes = ftell(file);
    rewind(file);
    data.resize(bytes > 0 ? static_cast<size_t>(bytes) / sizeof(T) : 0);
    data.resize(fread(data.data(), sizeof(T), data.size(), file));
    fclose(file);
}

int LoadIdxGrp(GameRuntime& game, const std::string& stridx, const std::string& strgrp,
    std::vector<int>& idxarray, std::vector<uint8_t>& grparray)
{
    ReadBinaryVector(game, stridx, idxarray);
    if (idxarray.empty())
    {
        return 0;
    }
    ReadBinaryVector(game, strgrp, grparray);
    return (int)idxarray.size();
}

static void ValidateGameplayFiles(GameRuntime& game)
{
    auto checkCondition = [](bool ok, const std::string& reason)
    { if (!ok) throw std::runtime_error(reason); };
    auto check = [&](const char* file, uintmax_t minimum, bool exact = false)
    {
        auto path = std::filesystem::path(game.content.AppPath) / file;
        checkCondition(std::filesystem::is_regular_file(path), std::string("Missing gameplay file: ") + file);
        auto size = std::filesystem::file_size(path);
        checkCondition(size >= minimum && (!exact || size == minimum), std::string("Unexpected gameplay file size: ") + file);
    };
    INIReaderNormal ini;
    ini.loadFile(game.content.AppPath + "kysmod.ini");
    int matches = ini.getInt("constant", "MAX_WEAPON_MATCH", 7);
    checkCondition(matches >= 0 && matches <= 100, "MAX_WEAPON_MATCH must be 0..100");
    check("list/leave.bin", sizeof(game.content.LeaveList));
    check("list/levelup.bin", sizeof(game.content.LevelUpList));
    // The supplied mod deliberately has only 64 effect entries (128 bytes).
    check("list/effect.bin", 2);
    checkCondition(std::filesystem::file_size(std::filesystem::path(game.content.AppPath) / "list/effect.bin") % 2 == 0, "Effect list has an incomplete entry");
    check("list/match.bin", static_cast<uintmax_t>(matches) * 6);
    for (const char* file : { "resource/earth.002", "resource/surface.002", "resource/building.002", "resource/buildx.002", "resource/buildy.002" })
    {
        check(file, 480 * 480 * 2, true);
    }
}



void ReadGameplayContent(GameRuntime& game)
{
    ValidateGameplayFiles(game);
    std::string filename = game.content.AppPath + "kysmod.ini";

    // INI解析
    INIReaderNormal ini;
    ini.loadFile(filename);

    game.content.ITEM_BEGIN_PIC = ini.getInt("constant", "ITEM_BEGIN_PIC", 3501);
    game.content.MAX_HEAD_NUM = ini.getInt("constant", "MAX_HEAD_NUM", 189);
    game.content.BEGIN_EVENT = ini.getInt("constant", "BEGIN_EVENT", 691);
    game.content.BEGIN_SCENE = ini.getInt("constant", "BEGIN_SCENE", 70);
    game.content.BEGIN_Sx = ini.getInt("constant", "BEGIN_Sx", 20);
    game.content.BEGIN_Sy = ini.getInt("constant", "BEGIN_Sy", 19);
    game.content.SOFTSTAR_BEGIN_TALK = ini.getInt("constant", "SOFTSTAR_BEGIN_TALK", 2547);
    game.content.SOFTSTAR_NUM_TALK = ini.getInt("constant", "SOFTSTAR_NUM_TALK", 18);
    game.content.MAX_PHYSICAL_POWER = ini.getInt("constant", "MAX_PHYSICAL_POWER", 100);
    game.content.BEGIN_WALKPIC = ini.getInt("constant", "BEGIN_WALKPIC", 2501);
    game.content.MONEY_ID = ini.getInt("constant", "MONEY_ID", 174);
    game.content.COMPASS_ID = ini.getInt("constant", "COMPASS_ID", 182);
    game.content.BEGIN_LEAVE_EVENT = ini.getInt("constant", "BEGIN_LEAVE_EVENT", 950);
    game.content.BEGIN_BATTLE_ROLE_PIC = ini.getInt("constant", "BEGIN_BATTLE_ROLE_PIC", 2553);
    game.content.MAX_LEVEL = ini.getInt("constant", "MAX_LEVEL", 30);
    game.content.MAX_WEAPON_MATCH = ini.getInt("constant", "MAX_WEAPON_MATCH", 7);
    game.content.MIN_KNOWLEDGE = ini.getInt("constant", "MIN_KNOWLEDGE", 80);
    game.content.MAX_HP = ini.getInt("constant", "MAX_HP", 999);
    game.content.MAX_MP = ini.getInt("constant", "MAX_MP", 999);
    game.content.LIFE_HURT = ini.getInt("constant", "LIFE_HURT", 10);
    game.content.POISON_HURT = ini.getInt("constant", "POISON_HURT", 10);
    game.content.MED_LIFE = ini.getInt("constant", "MED_LIFE", 4);
    game.content.NOVEL_BOOK = ini.getInt("constant", "NOVEL_BOOK", 144);
    game.content.MAX_ADD_PRO = ini.getInt("constant", "MAX_ADD_PRO", 0);
    game.content.MAX_ITEM_AMOUNT = ini.getInt("constant", "MAX_ITEM_AMOUNT", 200);
    if (game.content.MAX_ITEM_AMOUNT < 0) throw std::runtime_error("MAX_ITEM_AMOUNT must be nonnegative");
    // A beginning-screen load has no campaign records yet. Establish the
    // content's inventory layout before validating an incoming save.
    if (game.state.RItemList.empty())
        game.state.RItemList.assign(game.content.MAX_ITEM_AMOUNT, TItemList{-1, 0});

    game.state.SEMIREAL = ini.getInt("system", "SEMIREAL", 0);
    game.state.EXP_RATE = ini.getReal("system", "EXP_RATE", 1.0);

    for (int i = 0; i < 16; i++)
    {
        auto keybuf = std::format("MaxProList{}", 43 + i);
        game.content.MaxProList[i] = ini.getInt("constant", keybuf, 100);
    }
    if (game.content.LIFE_HURT == 0)
    {
        game.content.LIFE_HURT = 1;
    }
    if (game.content.POISON_HURT == 0)
    {
        game.content.POISON_HURT = 1;
    }

    ReadFileToBuffer((char*)game.content.Earth, game.content.AppPath + "resource/earth.002", 480 * 480 * 2, 0);
    ReadFileToBuffer((char*)game.content.Surface, game.content.AppPath + "resource/surface.002", 480 * 480 * 2, 0);
    ReadFileToBuffer((char*)game.content.Building, game.content.AppPath + "resource/building.002", 480 * 480 * 2, 0);
    ReadFileToBuffer((char*)game.content.BuildX, game.content.AppPath + "resource/buildy.002", 480 * 480 * 2, 0);
    ReadFileToBuffer((char*)game.content.BuildY, game.content.AppPath + "resource/buildx.002", 480 * 480 * 2, 0);

    ReadFileToBuffer((char*)game.content.LeaveList, game.content.AppPath + "list/leave.bin", 200, 0);
    ReadFileToBuffer((char*)game.content.EffectList, game.content.AppPath + "list/effect.bin", 400, 0);
    ReadFileToBuffer((char*)game.content.LevelUpList, game.content.AppPath + "list/levelup.bin", 200, 0);
    LoadGameRules(game, filename);
    ReadFileToBuffer((char*)game.content.MatchList, game.content.AppPath + "list/match.bin", game.content.MAX_WEAPON_MATCH * 3 * 2, 0);

    if (LoadIdxGrp(game, game.content.AppPath + "resource/kdef.idx", game.content.AppPath + "resource/kdef.grp", game.content.KIdx, game.content.KDef) <= 0 ||
        LoadIdxGrp(game, game.content.AppPath + "resource/talk.idx", game.content.AppPath + "resource/talk.grp", game.content.TIdx, game.content.TDef) <= 0)
        throw std::runtime_error("Missing script or dialogue data");
    ReadBinaryVector(game, game.content.AppPath + "resource/war.sta", game.content.battles);
    ReadBinaryVector(game, game.content.AppPath + "resource/warfld.idx", game.content.battleFieldOffsets);
    ReadBinaryVector(game, game.content.AppPath + "resource/warfld.grp", game.content.battleFields);
    if (game.content.battles.empty() || game.content.battleFields.empty())
        throw std::runtime_error("Missing battle data");
    game.content.identity = FingerprintGameContent(game).current;
}

namespace
{
void Require(bool condition, const std::string& reason)
{
    if (!condition) throw std::runtime_error(reason);
}
}
ContentFingerprint FingerprintGameContent(const GameRuntime& game)
{
    ContentFingerprint result;
        auto offsets = ReadNativeRecordLayout(game);
        int scenes = (offsets[3] - offsets[2]) / sizeof(TScene);
        for (auto [file, expected] :
             std::initializer_list<std::pair<const char *, uintmax_t>>{{"save/ranger.grp", static_cast<uintmax_t>(offsets[5])},
                                                                       {"save/allsin.grp", static_cast<uintmax_t>(scenes) * 49152},
                                                                       {"save/alldef.grp", static_cast<uintmax_t>(scenes) * 4400}})
        {
            Require(fs::file_size(fs::path(game.content.AppPath) / file) == expected, std::string("Unexpected size: ") + file);
        }
        result.current = 14695981039346656037ull;
        for (const char *file : {"kysmod.ini", "save/ranger.idx", "save/ranger.grp", "save/allsin.grp", "save/alldef.grp",
                                 "resource/kdef.idx", "resource/kdef.grp", "resource/talk.idx", "resource/talk.grp", "resource/war.sta",
                                 "resource/warfld.idx", "resource/warfld.grp"})
        {
            std::ifstream input(fs::path(game.content.AppPath) / file, std::ios::binary);
            Require(input.good(), "Cannot fingerprint mod files");
            char buffer[16384];
            while (input.read(buffer, sizeof(buffer)) || input.gcount())
            {
                for (int i = 0; i < input.gcount(); ++i)
                {
                    result.current ^= static_cast<unsigned char>(buffer[i]);
                    result.current *= 1099511628211ull;
                }
            }
        }
        result.legacy = result.current;
        for (const char *file : {"list/leave.bin", "list/effect.bin", "list/levelup.bin", "list/match.bin", "resource/earth.002",
                                 "resource/surface.002", "resource/building.002", "resource/buildx.002", "resource/buildy.002"})
        {
            for (const char *p = file; *p; ++p)
            {
                result.current ^= static_cast<unsigned char>(*p);
                result.current *= 1099511628211ull;
            }
            result.current ^= fs::file_size(fs::path(game.content.AppPath) / file);
            result.current *= 1099511628211ull;
            std::ifstream input(fs::path(game.content.AppPath) / file, std::ios::binary);
            Require(input.good(), std::string("Cannot fingerprint gameplay file: ") + file);
            char buffer[16384];
            while (input.read(buffer, sizeof(buffer)) || input.gcount())
            {
                for (int i = 0; i < input.gcount(); ++i)
                {
                    result.current ^= static_cast<unsigned char>(buffer[i]);
                    result.current *= 1099511628211ull;
                }
            }
        }
    return result;
}
