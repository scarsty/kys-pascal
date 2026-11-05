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

static void validateGameplayFiles(const GameContent& content)
{
    auto checkCondition = [](bool ok, const std::string& reason)
    { if (!ok) throw std::runtime_error(reason); };
    auto check = [&](const char* file, uintmax_t minimum, bool exact = false)
    {
        auto path = std::filesystem::path(content.appPath) / file;
        checkCondition(std::filesystem::is_regular_file(path), std::string("Missing gameplay file: ") + file);
        auto size = std::filesystem::file_size(path);
        checkCondition(size >= minimum && (!exact || size == minimum), std::string("Unexpected gameplay file size: ") + file);
    };
    INIReaderNormal ini;
    ini.loadFile(content.appPath + "kysmod.ini");
    int matches = ini.getInt("constant", "MAX_WEAPON_MATCH", 7);
    checkCondition(matches >= 0 && matches <= 100, "MAX_WEAPON_MATCH must be 0..100");
    check("list/leave.bin", sizeof(content.leaveList));
    check("list/levelup.bin", sizeof(content.levelUpList));
    // The supplied mod deliberately has only 64 effect entries (128 bytes).
    check("list/effect.bin", 2);
    checkCondition(std::filesystem::file_size(std::filesystem::path(content.appPath) / "list/effect.bin") % 2 == 0, "Effect list has an incomplete entry");
    check("list/match.bin", static_cast<uintmax_t>(matches) * 6);
    for (const char* file : { "resource/earth.002", "resource/surface.002", "resource/building.002", "resource/buildx.002", "resource/buildy.002" })
    {
        check(file, 480 * 480 * 2, true);
    }
}

void readGameplayContent(GameContent& content)
{
    validateGameplayFiles(content);
    std::string filename = content.appPath + "kysmod.ini";

    // INI解析
    INIReaderNormal ini;
    ini.loadFile(filename);

    content.itemBeginPic = ini.getInt("constant", "ITEM_BEGIN_PIC", 3501);
    content.maxHeadNum = ini.getInt("constant", "MAX_HEAD_NUM", 189);
    content.beginEvent = ini.getInt("constant", "BEGIN_EVENT", 691);
    content.beginScene = ini.getInt("constant", "BEGIN_SCENE", 70);
    content.beginSx = ini.getInt("constant", "BEGIN_Sx", 20);
    content.beginSy = ini.getInt("constant", "BEGIN_Sy", 19);
    content.softstarBeginTalk = ini.getInt("constant", "SOFTSTAR_BEGIN_TALK", 2547);
    content.softstarNumTalk = ini.getInt("constant", "SOFTSTAR_NUM_TALK", 18);
    content.maxPhysicalPower = ini.getInt("constant", "MAX_PHYSICAL_POWER", 100);
    content.beginWalkPic = ini.getInt("constant", "BEGIN_WALKPIC", 2501);
    content.moneyId = ini.getInt("constant", "MONEY_ID", 174);
    content.compassId = ini.getInt("constant", "COMPASS_ID", 182);
    content.beginLeaveEvent = ini.getInt("constant", "BEGIN_LEAVE_EVENT", 950);
    content.beginBattleRolePic = ini.getInt("constant", "BEGIN_BATTLE_ROLE_PIC", 2553);
    content.maxLevel = ini.getInt("constant", "MAX_LEVEL", 30);
    content.maxWeaponMatch = ini.getInt("constant", "MAX_WEAPON_MATCH", 7);
    content.minKnowledge = ini.getInt("constant", "MIN_KNOWLEDGE", 80);
    content.maxHp = ini.getInt("constant", "MAX_HP", 999);
    content.maxMp = ini.getInt("constant", "MAX_MP", 999);
    content.lifeHurt = ini.getInt("constant", "LIFE_HURT", 10);
    content.poisonHurt = ini.getInt("constant", "POISON_HURT", 10);
    content.medLife = ini.getInt("constant", "MED_LIFE", 4);
    content.novelBook = ini.getInt("constant", "NOVEL_BOOK", 144);
    content.initialMaxAddPro = ini.getInt("constant", "MAX_ADD_PRO", 0);
    content.maxItemAmount = ini.getInt("constant", "MAX_ITEM_AMOUNT", 200);
    if (content.maxItemAmount < 0) throw std::runtime_error("MAX_ITEM_AMOUNT must be nonnegative");

    content.initialSemiRealTime = ini.getInt("system", "SEMIREAL", 0);
    content.initialExpRate = ini.getReal("system", "EXP_RATE", 1.0);

    for (int i = 0; i < 16; i++)
    {
        auto keybuf = std::format("MaxProList{}", 43 + i);
        content.maxProList[i] = ini.getInt("constant", keybuf, 100);
    }
    if (content.lifeHurt == 0)
    {
        content.lifeHurt = 1;
    }
    if (content.poisonHurt == 0)
    {
        content.poisonHurt = 1;
    }

    readFileToBuffer((char*)content.earth, content.appPath + "resource/earth.002", 480 * 480 * 2, 0);
    readFileToBuffer((char*)content.surface, content.appPath + "resource/surface.002", 480 * 480 * 2, 0);
    readFileToBuffer((char*)content.building, content.appPath + "resource/building.002", 480 * 480 * 2, 0);
    readFileToBuffer((char*)content.buildX, content.appPath + "resource/buildy.002", 480 * 480 * 2, 0);
    readFileToBuffer((char*)content.buildY, content.appPath + "resource/buildx.002", 480 * 480 * 2, 0);

    readFileToBuffer((char*)content.leaveList, content.appPath + "list/leave.bin", 200, 0);
    readFileToBuffer((char*)content.effectList, content.appPath + "list/effect.bin", 400, 0);
    readFileToBuffer((char*)content.levelUpList, content.appPath + "list/levelup.bin", 200, 0);
    loadGameRules(content, filename);
    readFileToBuffer((char*)content.matchList, content.appPath + "list/match.bin", content.maxWeaponMatch * 3 * 2, 0);

    if (loadIdxGrp(content.appPath + "resource/kdef.idx", content.appPath + "resource/kdef.grp", content.scriptOffsets, content.scriptBytes) <= 0 ||
        loadIdxGrp(content.appPath + "resource/talk.idx", content.appPath + "resource/talk.grp", content.talkOffsets, content.talkBytes) <= 0)
        throw std::runtime_error("Missing script or dialogue data");
    readBinaryVector(content.appPath + "resource/war.sta", content.battles);
    readBinaryVector(content.appPath + "resource/warfld.idx", content.battleFieldOffsets);
    readBinaryVector(content.appPath + "resource/warfld.grp", content.battleFields);
    if (content.battles.empty() || content.battleFields.empty())
        throw std::runtime_error("Missing battle data");
    content.identity = fingerprintGameContent(content).current;
}

void initializeCampaignState(GameState& state, const GameContent& content)
{
    state.maxAddPro = content.initialMaxAddPro;
    state.semiRealTime = content.initialSemiRealTime;
    state.expRate = content.initialExpRate;
    state.ruleConfig = content.initialRuleConfig;
    state.ruleRuntime = {};
    state.inventory.assign(content.maxItemAmount, TItemList{-1, 0});
}

namespace
{
void require(bool condition, const std::string& reason)
{
    if (!condition) throw std::runtime_error(reason);
}
}
ContentFingerprint fingerprintGameContent(const GameContent& content)
{
    ContentFingerprint result;
        auto offsets = readNativeRecordLayout(content);
        int scenes = (offsets[3] - offsets[2]) / sizeof(TScene);
        for (auto [file, expected] :
             std::initializer_list<std::pair<const char *, uintmax_t>>{{"save/ranger.grp", static_cast<uintmax_t>(offsets[5])},
                                                                       {"save/allsin.grp", static_cast<uintmax_t>(scenes) * 49152},
                                                                       {"save/alldef.grp", static_cast<uintmax_t>(scenes) * 4400}})
        {
            require(fs::file_size(fs::path(content.appPath) / file) == expected, std::string("Unexpected size: ") + file);
        }
        result.current = 14695981039346656037ull;
        for (const char *file : {"kysmod.ini", "save/ranger.idx", "save/ranger.grp", "save/allsin.grp", "save/alldef.grp",
                                 "resource/kdef.idx", "resource/kdef.grp", "resource/talk.idx", "resource/talk.grp", "resource/war.sta",
                                 "resource/warfld.idx", "resource/warfld.grp"})
        {
            std::ifstream input(fs::path(content.appPath) / file, std::ios::binary);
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
            result.current ^= fs::file_size(fs::path(content.appPath) / file);
            result.current *= 1099511628211ull;
            std::ifstream input(fs::path(content.appPath) / file, std::ios::binary);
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
