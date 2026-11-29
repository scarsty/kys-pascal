#pragma once

#include "kys_script.h"
#include "kys_script_battle.h"
#include "kys_script_campaign.h"
#include <cstring>

namespace kysppc
{
// Borrowed access to the original word storage and byte-oriented Big5 strings.
// Offsets supplied by scripts are byte offsets into packed records.
class ScriptMemoryView
{
public:
    ScriptMemoryView(ScriptMachine& scripts, Campaign& campaign, BattleSystem& battle)
        : scripts_(*scripts.data_), campaign_(campaign), battle_(battle) {}
    int16_t& word(int index) const { return scripts_.x50[index]; }
    char* bytes(int wordIndex) const { return reinterpret_cast<char*>(&word(wordIndex)); }
    void clear() const { std::memset(scripts_.x50, 0, sizeof(scripts_.x50)); }
    int16_t* recordWord(int kind, int record, int byteOffset) const
    {
        switch (kind)
        {
        case 0: return &campaign_.role(record).Data[byteOffset / 2];
        case 1: return &campaign_.item(record).Data[byteOffset / 2];
        case 2: return &campaign_.scene(record).Data[byteOffset / 2];
        case 3: return &campaign_.magic(record).Data[byteOffset / 2];
        case 4: return &campaign_.shop(record).Data[byteOffset / 2];
        default: return nullptr;
        }
    }
    int16_t& battleWord(int record, int byteOffset) const { return battle_.actor(record).Data[byteOffset / 2]; }
    const char* recordName(int kind, int record) const
    {
        switch (kind)
        {
        case 0: return campaign_.role(record).Name;
        case 1: return campaign_.item(record).Name;
        case 2: return campaign_.scene(record).Name;
        case 3: return campaign_.magic(record).Name;
        default: return "";
        }
    }
private:
    ScriptData& scripts_;
    ScriptBattleAccess battle_;
    ScriptCampaignAccess campaign_;
};

namespace scriptAddress
{
inline constexpr int inventory = 0x18FE2C, palette = 0x051C83;
inline constexpr int sceneX = 0x1D295A, sceneY = 0x1D295C, scene = 0x1D295E;
inline constexpr int worldX = 0x1C0B88, worldY = 0x1C0B8C, clock = 0x1C0B90;
inline constexpr int alwaysOne = 0x05B53A, facing = 0x0544F2, scriptWord = 0x1E6ED6;
inline constexpr int aimX = 0x556DA, aimY = 0x556DC, battleField = 0x1E4A04, battleFieldEnd = 0x1E6A04;
}
}
