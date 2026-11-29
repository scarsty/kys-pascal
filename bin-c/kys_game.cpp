#include "kys_game.h"
#include "kys_campaign.h"
#include "kys_queries.h"
#include "kys_rules.h"
#include "kys_view.h"
#include "mods/mod.h"

#include <algorithm>
#include <cmath>

namespace kysppc
{

std::vector<BattleTile> reachableBattleTiles(const BattleView& game, int actor)
{
    if (actor < 0 || actor >= game.state.battle.battleRoleCount || game.state.battle.battleRoles[actor].Dead) return {};
    const auto selection = buildBattleSelection(game.state, actor, BattleSelectionMode::Movement, game.state.battle.battleRoles[actor].Step);
    std::vector<BattleTile> out;
    for (int x = 0; x < 64; ++x)
        for (int y = 0; y < 64; ++y)
            if (selection.distance[x][y] > 0 && game.state.battle.battleField[2][x][y] < 0) out.push_back({x, y, selection.distance[x][y]});
    return out;
}

BattleActionInfo evaluateBattleAction(const BattleView& game, int actor, const BattleCommand &c, bool validateTarget)
{
    BattleActionInfo info;
    auto reject = [&](const char *reason) {
        info.available = false;
        info.reason = reason;
        return info;
    };
    if (c.action < BattleAction::Move || c.action > BattleAction::None) return reject("Unknown battle action");
    if (actor < 0 || actor >= game.state.battle.battleRoleCount || game.state.battle.battleRoles[actor].Dead) return reject("Choose a living battle actor");
    if (c.x < -1 || c.x >= 64 || c.y < -1 || c.y >= 64) return reject("Battle coordinates must be 0..63");
    if (c.action != BattleAction::Auto && !c.autoModes.empty()) return reject("Auto modes require an auto command");
    std::vector<int> modeActors;
    for (const auto& choice : c.autoModes)
    {
        if (choice.actor < 0 || choice.actor >= game.state.battle.battleRoleCount || game.state.battle.battleRoles[choice.actor].Dead ||
            game.state.battle.battleRoles[choice.actor].Team != 0 || choice.mode < 0 || choice.mode > 3 ||
            std::find(modeActors.begin(), modeActors.end(), choice.actor) != modeActors.end())
            return reject("Choose one valid auto mode per living party actor");
        modeActors.push_back(choice.actor);
    }
    const auto &b = game.state.battle.battleRoles[actor];
    const auto &r = game.state.campaign.roles[b.rnum];
    switch (c.action)
    {
    case BattleAction::Move:
        if (b.Step <= 0) return reject("No movement available");
        info.range = b.Step;
        info.needsTarget = true;
        break;
    case BattleAction::Attack: {
        info.minimumStamina = 10;
        int slot = c.magicSlot;
        if (!validateTarget && slot < 0)
            for (int i = 0; i < 10; ++i)
                if (r.Magic[i] > 0)
                {
                    slot = i;
                    break;
                }
        if (slot < 0 || slot >= 10 || r.Magic[slot] <= 0 || r.Magic[slot] >= game.state.campaign.magicCount) return reject("Magic slot is unavailable");
        int level = std::clamp<int>(r.MagLevel[slot] / 100, 0, 9);
        const auto &m = game.state.campaign.magics[r.Magic[slot]];
        info.range = m.MoveDistance[level];
        info.area = m.AttAreaType;
        info.radius = m.AttDistance[level];
        info.mpCost = battleRules(game).inspectMagic(&r, m, level + 1).mpCost;
        if (info.area < 0 || info.area > 3) return reject("Unknown native attack area");
        info.needsTarget = info.area != 2;
        break;
    }
    case BattleAction::Poison:
        info.minimumStamina = 30;
        if (r.UsePoi <= 0) return reject("Poison needs skill > 0");
        info.range = std::min(r.UsePoi / 15 + 1, 15);
        info.needsTarget = true;
        break;
    case BattleAction::Medicine:
    case BattleAction::Detox: {
        info.minimumStamina = 50;
        int skill = c.action == BattleAction::Medicine ? r.Medicine : r.MedPoi;
        if (skill <= 0) return reject("Medicine/detox needs skill > 0");
        info.range = std::min(skill / 15 + 1, 15);
        info.needsTarget = true;
        break;
    }
    case BattleAction::Item: {
        if (!validateTarget && c.item < 0) break;
        if (c.item < 0 || c.item >= game.state.campaign.itemCount) return reject("Invalid item");
        bool owned = game.campaign.itemQuantity(c.item) > 0;
        if (!owned) return reject("Item is not owned");
        auto type = static_cast<BattleItemCategory>(game.state.campaign.items[c.item].ItemType);
        if (type != BattleItemCategory::MedicineOrFood && type != BattleItemCategory::HiddenWeapon) return reject("Battle items must be medicine/food or hidden weapons");
        if (type == BattleItemCategory::HiddenWeapon)
        {
            info.range = r.HidWeapon / 15 + 1;
            // The native scripted-item hook runs before target selection.
            info.needsTarget = game.state.campaign.items[c.item].Unknown7 <= 0;
        }
        break;
    }
    case BattleAction::Wait:
        if (game.state.campaign.semiRealTime) return reject("Waiting is unavailable in the progress scheduler");
        break;
    case BattleAction::Special:
        if (mods::active(game).battleSpecialEvent() < 0) return reject("This mod has no special battle event");
        break;
    default:
        break;
    }
    if (r.PhyPower < info.minimumStamina) return reject("Stamina below action minimum");
    if (!validateTarget || !info.needsTarget) return info;
    if (c.x < 0 || c.x >= 64 || c.y < 0 || c.y >= 64) return reject("Battle coordinates must be 0..63");
    int distance = std::abs(c.x - b.X) + std::abs(c.y - b.Y);
    if (c.action == BattleAction::Move)
    {
        auto tiles = reachableBattleTiles(game, actor);
        if (std::none_of(tiles.begin(), tiles.end(), [&](const auto &t) { return t.x == c.x && t.y == c.y; }))
            return reject("Unreachable/occupied battle destination");
    }
    else if (c.action == BattleAction::Attack)
    {
        if (info.area == 1 ? distance != 1 : distance > info.range) return reject("Target outside native magic range");
    }
    else
    {
        int target = game.state.battle.battleField[2][c.x][c.y];
        if (target < 0 || game.state.battle.battleRoles[target].Dead) return reject("Target must be a living actor");
        bool friendly = c.action == BattleAction::Medicine || c.action == BattleAction::Detox;
        if ((game.state.battle.battleRoles[target].Team == b.Team) != friendly) return reject("Target on wrong team");
        if (distance > info.range) return reject("Target outside native skill range");
    }
    return info;
}

bool validAimTarget(const BattleView& game, int x, int y, int range)
{
    return x >= 0 && x < 64 && y >= 0 && y < 64 && std::abs(x - game.state.battle.battleCursorX) + std::abs(y - game.state.battle.battleCursorY) <= range && game.state.battle.battleField[3][x][y] >= 0;
}

} // namespace kysppc
