#pragma once

#include <cstdint>
#include <cstddef>
#include <iterator>

namespace kysppc
{

// 基本类型别名
using uint32 = uint32_t;
using uint16 = uint16_t;

// ---- 结构体定义 ----

struct TPosition
{
    int x = 0, y = 0;
};

struct TItemList
{
    int16_t Number = -1;
    int16_t Amount = 0;
};

struct TBuildInfo
{
    int c = 0;
    int b = 0, x = 0, y = 0;
};

struct TCol
{
    uint8_t r = 0, g = 0, b = 0;
};

struct TCloud
{
    int Picnum = 0;
    int Shadow = 0;
    int Alpha = 0;
    uint32 mixColor = 0;
    int mixAlpha = 0;
    int Positionx = 0, Positiony = 0, Speedx = 0, Speedy = 0;
};

// ---- 游戏核心数据结构 ----
// 这些结构体使用union实现按元素/按数组两种访问方式, 对应Pascal中的variant record

#pragma pack(push, 1)

struct TRole
{
    union
    {
        struct
        {
            int16_t ListNum, HeadNum, IncLife, UnUse;
            char Name[10];    // ansichar
            char Nick[10];
            int16_t Sexual, Level;
            uint16 Exp;
            int16_t CurrentHP, MaxHP, Hurt, Poison, PhyPower;
            uint16 ExpForMakeItem;
            int16_t Equip[2];
            int16_t AmiFrameNum[5], AmiDelay[5], SoundDelay[5];
            int16_t MPType, CurrentMP, MaxMP;
            int16_t Attack, Speed, Defence, Medicine, UsePoi, MedPoi, DefPoi;
            int16_t Fist, Sword, Knife, Unusual, HidWeapon;
            int16_t Knowledge, Ethics, AttPoi, AttTwice, Repute, Aptitude, PracticeBook;
            uint16 ExpForBook;
            int16_t Magic[10], MagLevel[10];
            int16_t TakingItem[4], TakingItemAmount[4];
        };

        int16_t Data[91];
    };
};

struct TItem
{
    union
    {
        struct
        {
            int16_t ListNum;
            char Name[20];
            char Name1[20];
            char Introduction[30];
            int16_t Magic, AmiNum, User, EquipType, ShowIntro, ItemType, Unknown5, Unknown6, Unknown7;
            int16_t AddCurrentHP, AddMaxHP, AddPoi, AddPhyPower, ChangeMPType, AddCurrentMP, AddMaxMP;
            int16_t AddAttack, AddSpeed, AddDefence, AddMedicine, AddUsePoi, AddMedPoi, AddDefPoi;
            int16_t AddFist, AddSword, AddKnife, AddUnusual, AddHidWeapon, AddKnowledge, AddEthics, AddAttTwice, AddAttPoi;
            int16_t OnlyPracRole, NeedMPType, NeedMP, NeedAttack, NeedSpeed, NeedUsePoi, NeedMedicine, NeedMedPoi;
            int16_t NeedFist, NeedSword, NeedKnife, NeedUnusual, NeedHidWeapon, NeedAptitude;
            int16_t NeedExp, NeedExpForItem, NeedMaterial;
            int16_t GetItem[5], NeedMatAmount[5];
        };

        int16_t Data[95];
    };
};

struct TScene
{
    union
    {
        struct
        {
            int16_t ListNum;
            char Name[10];
            int16_t ExitMusic, EntranceMusic;
            int16_t JumpScene, EnCondition;
            int16_t MainEntranceY1, MainEntranceX1, MainEntranceY2, MainEntranceX2;
            int16_t EntranceY, EntranceX;
            int16_t ExitY[3], ExitX[3];
            int16_t JumpY1, JumpX1, JumpY2, JumpX2;
        };

        int16_t Data[26];
    };
};

struct TMagic
{
    union
    {
        struct
        {
            int16_t ListNum;
            char Name[10];
            int16_t Unknown[5];
            int16_t SoundNum, MagicType, AmiNum, HurtType, AttAreaType, NeedMP, Poison;
            int16_t Attack[10], MoveDistance[10], AttDistance[10], AddMP[10], HurtMP[10];
        };

        int16_t Data[68];
    };
};

struct TShop
{
    union
    {
        struct
        {
            int16_t Item[5], Amount[5], Price[5];
        };

        int16_t Data[15];
    };
};

inline constexpr int ItemEffectRoleFields[] = {
    17, 18, 20, 21, 40, 41, 42, 43, 44, 45, 46, 47, 48, 49,
    50, 51, 52, 53, 54, 55, 56, 58, 57, 19
};
inline constexpr const char* ItemEffectNames[] = {
    "hp", "max_hp", "poison", "stamina", "mp_type", "mp", "max_mp", "attack", "speed", "defence",
    "medicine", "use_poison", "detox", "poison_resistance", "fist", "sword", "knife", "unusual",
    "hidden_weapon", "knowledge", "ethics", "attack_twice", "attack_poison", "injury"
};

struct TBattleRole
{
    union
    {
        struct
        {
            int16_t rnum, Team, Y, X, Face, Dead, Step, Acted;
            int16_t Pic, ShowNumber, UnUse1, UnUse2, UnUse3, ExpGot, Auto;
            int16_t RealSpeed, RealProgress, BHead, AutoMode;
        };

        int16_t Data[19];
    };
};

struct TWarData
{
    union
    {
        struct
        {
            int16_t Warnum;
            char Name[10];
            int16_t BFieldNum, ExpGot, MusicNum;
            int16_t TeamMate[6], AutoTeamMate[6], TeamY[6], TeamX[6];
            int16_t Enemy[20], EnemyY[20], EnemyX[20];
        };

        int16_t Data[0x5D];
    };
};

#pragma pack(pop)

inline constexpr size_t RecordStrides[] = { sizeof(TRole), sizeof(TItem), sizeof(TScene), sizeof(TMagic), sizeof(TShop) };
inline constexpr size_t RecordCapacities[] = {2032, 725, 201, 999, 11};

} // namespace kysppc
