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

// Item effect order is the legacy on-disk order, but consumers use named fields.
enum class ItemEffect { CurrentHP, MaxHP, Poison, PhysicalPower, MPType, CurrentMP, MaxMP,
    Attack, Speed, Defence, Medicine, UsePoison, Detox, PoisonResistance, Fist, Sword,
    Knife, Unusual, HiddenWeapon, Knowledge, Ethics, DoubleAttack, AttackPoison, Injury };
enum class ItemEffectKind { Additive, MPType, DoubleAttack, DerivedInjury };
enum class ItemEffectLimit { CurrentHP, MaxHP, Nonnegative, PhysicalPower, None, CurrentMP, MaxMP, Property, Injury };
struct ItemEffectDescriptor
{
    int16_t TRole::*role;
    int16_t TItem::*item; // nullptr for injury, which is derived from healing
    const char* name;
    const char* label;
    ItemEffectLimit limit;
    int propertyLimit; // index into maxProList for Property effects
    ItemEffectKind kind;
};
inline constexpr ItemEffectDescriptor ItemEffects[] = {
    {&TRole::CurrentHP, &TItem::AddCurrentHP, "hp", "生命", ItemEffectLimit::CurrentHP, -1, ItemEffectKind::Additive},
    {&TRole::MaxHP, &TItem::AddMaxHP, "max_hp", "生命最大值", ItemEffectLimit::MaxHP, -1, ItemEffectKind::Additive},
    {&TRole::Poison, &TItem::AddPoi, "poison", "中毒", ItemEffectLimit::Nonnegative, -1, ItemEffectKind::Additive},
    {&TRole::PhyPower, &TItem::AddPhyPower, "stamina", "體力", ItemEffectLimit::PhysicalPower, -1, ItemEffectKind::Additive},
    {&TRole::MPType, &TItem::ChangeMPType, "mp_type", "內力門路", ItemEffectLimit::None, -1, ItemEffectKind::MPType},
    {&TRole::CurrentMP, &TItem::AddCurrentMP, "mp", "內力", ItemEffectLimit::CurrentMP, -1, ItemEffectKind::Additive},
    {&TRole::MaxMP, &TItem::AddMaxMP, "max_mp", "內力最大值", ItemEffectLimit::MaxMP, -1, ItemEffectKind::Additive},
    {&TRole::Attack, &TItem::AddAttack, "attack", "攻擊", ItemEffectLimit::Property, 0, ItemEffectKind::Additive},
    {&TRole::Speed, &TItem::AddSpeed, "speed", "輕功", ItemEffectLimit::Property, 1, ItemEffectKind::Additive},
    {&TRole::Defence, &TItem::AddDefence, "defence", "防禦", ItemEffectLimit::Property, 2, ItemEffectKind::Additive},
    {&TRole::Medicine, &TItem::AddMedicine, "medicine", "醫療", ItemEffectLimit::Property, 3, ItemEffectKind::Additive},
    {&TRole::UsePoi, &TItem::AddUsePoi, "use_poison", "用毒", ItemEffectLimit::Property, 4, ItemEffectKind::Additive},
    {&TRole::MedPoi, &TItem::AddMedPoi, "detox", "解毒", ItemEffectLimit::Property, 5, ItemEffectKind::Additive},
    {&TRole::DefPoi, &TItem::AddDefPoi, "poison_resistance", "抗毒", ItemEffectLimit::Property, 6, ItemEffectKind::Additive},
    {&TRole::Fist, &TItem::AddFist, "fist", "拳掌", ItemEffectLimit::Property, 7, ItemEffectKind::Additive},
    {&TRole::Sword, &TItem::AddSword, "sword", "御劍", ItemEffectLimit::Property, 8, ItemEffectKind::Additive},
    {&TRole::Knife, &TItem::AddKnife, "knife", "耍刀", ItemEffectLimit::Property, 9, ItemEffectKind::Additive},
    {&TRole::Unusual, &TItem::AddUnusual, "unusual", "特殊", ItemEffectLimit::Property, 10, ItemEffectKind::Additive},
    {&TRole::HidWeapon, &TItem::AddHidWeapon, "hidden_weapon", "暗器", ItemEffectLimit::Property, 11, ItemEffectKind::Additive},
    {&TRole::Knowledge, &TItem::AddKnowledge, "knowledge", "武學", ItemEffectLimit::Property, 12, ItemEffectKind::Additive},
    {&TRole::Ethics, &TItem::AddEthics, "ethics", "品德", ItemEffectLimit::Property, 13, ItemEffectKind::Additive},
    {&TRole::AttTwice, &TItem::AddAttTwice, "attack_twice", "左右互搏", ItemEffectLimit::Property, 15, ItemEffectKind::DoubleAttack},
    {&TRole::AttPoi, &TItem::AddAttPoi, "attack_poison", "帶毒", ItemEffectLimit::Property, 14, ItemEffectKind::Additive},
    {&TRole::Hurt, nullptr, "injury", "受傷", ItemEffectLimit::Injury, -1, ItemEffectKind::DerivedInjury},
};
inline constexpr size_t itemEffectIndex(ItemEffect effect) { return static_cast<size_t>(effect); }

inline constexpr size_t RecordStrides[] = { sizeof(TRole), sizeof(TItem), sizeof(TScene), sizeof(TMagic), sizeof(TShop) };
inline constexpr size_t RecordCapacities[] = {2032, 725, 201, 999, 11};

} // namespace kysppc
