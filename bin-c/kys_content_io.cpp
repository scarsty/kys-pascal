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

namespace kysppc
{
namespace fs = std::filesystem;

char* readFileToBuffer(char* p, const std::string& filename, int size, int allocateBuffer)
{
    FILE* f = fopen(filename.c_str(), "rb");
    if (!f)
    {
        return p;
    }
    if (allocateBuffer && !p)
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

void freeFileBuffer(char*& p)
{
    delete[] p;
    p = nullptr;
}

int loadIdxGrp(const std::string& stridx, const std::string& strgrp,
    std::vector<int>& idxarray, std::vector<uint8_t>& grparray)
{
    readBinaryVector(stridx, idxarray);
    if (idxarray.empty())
    {
        return 0;
    }
    readBinaryVector(strgrp, grparray);
    return (int)idxarray.size();
}

static void validateGameplayFiles(GameRuntime& game)
{
    auto checkCondition = [](bool ok, const std::string& reason)
    { if (!ok) throw std::runtime_error(reason); };
    auto check = [&](const char* file, uintmax_t minimum, bool exact = false)
    {
        auto path = std::filesystem::path(game.content.appPath) / file;
        checkCondition(std::filesystem::is_regular_file(path), std::string("Missing gameplay file: ") + file);
        auto size = std::filesystem::file_size(path);
        checkCondition(size >= minimum && (!exact || size == minimum), std::string("Unexpected gameplay file size: ") + file);
    };
    INIReaderNormal ini;
    ini.loadFile(game.content.appPath + "kysmod.ini");
    int matches = ini.getInt("constant", "MAX_WEAPON_MATCH", 7);
    checkCondition(matches >= 0 && matches <= 100, "MAX_WEAPON_MATCH must be 0..100");
    check("list/leave.bin", sizeof(game.content.leaveList));
    check("list/levelup.bin", sizeof(game.content.levelUpList));
    // The supplied mod deliberately has only 64 effect entries (128 bytes).
    check("list/effect.bin", 2);
    checkCondition(std::filesystem::file_size(std::filesystem::path(game.content.appPath) / "list/effect.bin") % 2 == 0, "Effect list has an incomplete entry");
    check("list/match.bin", static_cast<uintmax_t>(matches) * 6);
    for (const char* file : { "resource/earth.002", "resource/surface.002", "resource/building.002", "resource/buildx.002", "resource/buildy.002" })
    {
        check(file, 480 * 480 * 2, true);
    }
}

void readGameplayContent(GameRuntime& game)
{
    validateGameplayFiles(game);
    std::string filename = game.content.appPath + "kysmod.ini";

    // INI解析
    INIReaderNormal ini;
    ini.loadFile(filename);

    game.content.itemBeginPic = ini.getInt("constant", "ITEM_BEGIN_PIC", 3501);
    game.content.maxHeadNum = ini.getInt("constant", "MAX_HEAD_NUM", 189);
    game.content.beginEvent = ini.getInt("constant", "BEGIN_EVENT", 691);
    game.content.beginScene = ini.getInt("constant", "BEGIN_SCENE", 70);
    game.content.beginSx = ini.getInt("constant", "BEGIN_Sx", 20);
    game.content.beginSy = ini.getInt("constant", "BEGIN_Sy", 19);
    game.content.softstarBeginTalk = ini.getInt("constant", "SOFTSTAR_BEGIN_TALK", 2547);
    game.content.softstarNumTalk = ini.getInt("constant", "SOFTSTAR_NUM_TALK", 18);
    game.content.maxPhysicalPower = ini.getInt("constant", "MAX_PHYSICAL_POWER", 100);
    game.content.beginWalkPic = ini.getInt("constant", "BEGIN_WALKPIC", 2501);
    game.content.moneyId = ini.getInt("constant", "MONEY_ID", 174);
    game.content.compassId = ini.getInt("constant", "COMPASS_ID", 182);
    game.content.beginLeaveEvent = ini.getInt("constant", "BEGIN_LEAVE_EVENT", 950);
    game.content.beginBattleRolePic = ini.getInt("constant", "BEGIN_BATTLE_ROLE_PIC", 2553);
    game.content.maxLevel = ini.getInt("constant", "MAX_LEVEL", 30);
    game.content.maxWeaponMatch = ini.getInt("constant", "MAX_WEAPON_MATCH", 7);
    game.content.minKnowledge = ini.getInt("constant", "MIN_KNOWLEDGE", 80);
    game.content.maxHp = ini.getInt("constant", "MAX_HP", 999);
    game.content.maxMp = ini.getInt("constant", "MAX_MP", 999);
    game.content.lifeHurt = ini.getInt("constant", "LIFE_HURT", 10);
    game.content.poisonHurt = ini.getInt("constant", "POISON_HURT", 10);
    game.content.medLife = ini.getInt("constant", "MED_LIFE", 4);
    game.content.novelBook = ini.getInt("constant", "NOVEL_BOOK", 144);
    game.state.maxAddPro = ini.getInt("constant", "MAX_ADD_PRO", 0);
    game.content.maxItemAmount = ini.getInt("constant", "MAX_ITEM_AMOUNT", 200);
    if (game.content.maxItemAmount < 0) throw std::runtime_error("MAX_ITEM_AMOUNT must be nonnegative");
    // A beginning-screen load has no campaign records yet. Establish the
    // content's inventory layout before validating an incoming save.
    if (game.state.inventory.empty())
        game.state.inventory.assign(game.content.maxItemAmount, TItemList{-1, 0});

    game.state.semiRealTime = ini.getInt("system", "SEMIREAL", 0);
    game.state.expRate = ini.getReal("system", "EXP_RATE", 1.0);

    for (int i = 0; i < 16; i++)
    {
        auto keybuf = std::format("MaxProList{}", 43 + i);
        game.content.maxProList[i] = ini.getInt("constant", keybuf, 100);
    }
    if (game.content.lifeHurt == 0)
    {
        game.content.lifeHurt = 1;
    }
    if (game.content.poisonHurt == 0)
    {
        game.content.poisonHurt = 1;
    }

    readFileToBuffer((char*)game.content.earth, game.content.appPath + "resource/earth.002", 480 * 480 * 2, 0);
    readFileToBuffer((char*)game.content.surface, game.content.appPath + "resource/surface.002", 480 * 480 * 2, 0);
    readFileToBuffer((char*)game.content.building, game.content.appPath + "resource/building.002", 480 * 480 * 2, 0);
    readFileToBuffer((char*)game.content.buildX, game.content.appPath + "resource/buildy.002", 480 * 480 * 2, 0);
    readFileToBuffer((char*)game.content.buildY, game.content.appPath + "resource/buildx.002", 480 * 480 * 2, 0);

    readFileToBuffer((char*)game.content.leaveList, game.content.appPath + "list/leave.bin", 200, 0);
    readFileToBuffer((char*)game.content.effectList, game.content.appPath + "list/effect.bin", 400, 0);
    readFileToBuffer((char*)game.content.levelUpList, game.content.appPath + "list/levelup.bin", 200, 0);
    loadGameRules(game, filename);
    readFileToBuffer((char*)game.content.matchList, game.content.appPath + "list/match.bin", game.content.maxWeaponMatch * 3 * 2, 0);

    if (loadIdxGrp(game.content.appPath + "resource/kdef.idx", game.content.appPath + "resource/kdef.grp", game.content.scriptOffsets, game.content.scriptBytes) <= 0 ||
        loadIdxGrp(game.content.appPath + "resource/talk.idx", game.content.appPath + "resource/talk.grp", game.content.talkOffsets, game.content.talkBytes) <= 0)
        throw std::runtime_error("Missing script or dialogue data");
    readBinaryVector(game.content.appPath + "resource/war.sta", game.content.battles);
    readBinaryVector(game.content.appPath + "resource/warfld.idx", game.content.battleFieldOffsets);
    readBinaryVector(game.content.appPath + "resource/warfld.grp", game.content.battleFields);
    if (game.content.battles.empty() || game.content.battleFields.empty())
        throw std::runtime_error("Missing battle data");
    game.content.identity = fingerprintGameContent(game).current;
}

namespace
{
void require(bool condition, const std::string& reason)
{
    if (!condition) throw std::runtime_error(reason);
}
}
ContentFingerprint fingerprintGameContent(const GameView& game)
{
    ContentFingerprint result;
        auto offsets = readNativeRecordLayout(game);
        int scenes = (offsets[3] - offsets[2]) / sizeof(TScene);
        for (auto [file, expected] :
             std::initializer_list<std::pair<const char *, uintmax_t>>{{"save/ranger.grp", static_cast<uintmax_t>(offsets[5])},
                                                                       {"save/allsin.grp", static_cast<uintmax_t>(scenes) * 49152},
                                                                       {"save/alldef.grp", static_cast<uintmax_t>(scenes) * 4400}})
        {
            require(fs::file_size(fs::path(game.content.appPath) / file) == expected, std::string("Unexpected size: ") + file);
        }
        result.current = 14695981039346656037ull;
        for (const char *file : {"kysmod.ini", "save/ranger.idx", "save/ranger.grp", "save/allsin.grp", "save/alldef.grp",
                                 "resource/kdef.idx", "resource/kdef.grp", "resource/talk.idx", "resource/talk.grp", "resource/war.sta",
                                 "resource/warfld.idx", "resource/warfld.grp"})
        {
            std::ifstream input(fs::path(game.content.appPath) / file, std::ios::binary);
            require(input.good(), "Cannot fingerprint mod files");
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
            result.current ^= fs::file_size(fs::path(game.content.appPath) / file);
            result.current *= 1099511628211ull;
            std::ifstream input(fs::path(game.content.appPath) / file, std::ios::binary);
            require(input.good(), std::string("Cannot fingerprint gameplay file: ") + file);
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

} // namespace kysppc
