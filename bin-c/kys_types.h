#pragma once

namespace kysppc
{
// Battle actor indices are only valid until the battle order is rearranged.
struct BattleActorIndex { int value; };
struct RoleId { int value; };
struct ItemId { int value; };
struct MagicSlot { int value; };
enum class BattleSelectionMode { Movement, TargetInRange, Occupied };
enum class BattleLayer { Actors = 2, Selection = 3, Effect = 4 };
enum class BattleItemCategory { MedicineOrFood = 3, HiddenWeapon = 4 };
struct BattlePosition { int x = -1, y = -1; };
} // namespace kysppc
