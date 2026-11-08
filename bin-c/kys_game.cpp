#include "kys_script_campaign.h"
#include "kys_operations.h"
#include "kys_queries.h"
#include "kys_content_io.h"
#include "kys_game_impl.h"
#include "kys_game.h"
#include "kys_backend.h"
#include "kys_battle.h"
#include "kys_battle_control.h"
#include "kys_script.h"
#include "kys_text.h"
#include "kys_event.h"
#include "kys_rules.h"
#include "mods/mod.h"
#include <algorithm>
#include <array>
#include <cstring>
#include <stdexcept>
#include <queue>
#include <variant>
#include <random>
#include <chrono>
#include <atomic>
#ifdef __EMSCRIPTEN__
#include <emscripten.h>
#endif
#include <type_traits>

namespace kysppc
{

uint32_t systemRandomSeed()
{
#ifdef __EMSCRIPTEN__
    return EM_ASM_INT({
        try { return globalThis.crypto.getRandomValues(new Uint32Array(1))[0]; }
        catch (error) {
            // No cryptographic source (for example an older, insecure browser).
            // Mix wall time, high-resolution time and a per-process serial.
            Module.kysSeedSerial = ((Module.kysSeedSerial || 0) + 1) >>> 0;
            return (Date.now() ^ Math.floor(performance.now() * 1000000) ^
                Math.imul(Module.kysSeedSerial, 0x9e3779b9)) >>> 0;
        }
    });
#else
    try
    {
        std::random_device source;
        return (uint32_t(source()) << 16) ^ uint32_t(source());
    }
    catch (...)
    {
        static std::atomic<uint32_t> serial{0};
        const auto ticks = std::chrono::high_resolution_clock::now().time_since_epoch().count();
        return uint32_t(ticks) ^ uint32_t(uint64_t(ticks) >> 32) ^ (++serial * 0x9e3779b9u);
    }
#endif
}

int GameplayRandom::next()
{
    state_ = state_ * 1664525u + 1013904223u;
    return static_cast<int>(state_ >> 1);
}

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

DismissResult Game::dismiss(int role)
{
    auto& runtime = *runtime_;
    DismissResult result{role};
    result.outcome = evaluateExplorationAction(runtime);
    if (!result.outcome.accepted) return result;
    if ((runtime.control.location != 0 && runtime.control.location != 1) || role <= 0 || role >= runtime.state.campaign.roleCount || !runtime.campaign.isPartyMember(role))
    {
        result.outcome = rejectAction("Choose a non-protagonist party member outside battle");
        return result;
    }
    auto leave = std::find(std::begin(runtime.content.leaveList), std::end(runtime.content.leaveList), role);
    if (leave == std::end(runtime.content.leaveList)) result.outcome = rejectAction("Role has no native leave event");
    else
    {
        invokeScript({runtime.content.beginLeaveEvent + static_cast<int>(leave - std::begin(runtime.content.leaveList)) * 2, -1, true});

    }
    return result;
}
DebugResult Game::debug(const DebugCommand &command)
{
    auto& runtime = *runtime_;
    const auto availability = evaluateExplorationAction(runtime);
    if (!availability.accepted) return {"DEBUG state mutation / script invocation; excludes normal progression evidence", availability};
    int scene = command.scene == -1 ? runtime.state.exploration.currentScene : command.scene;
    if (!(scene >= 0 && scene < runtime.state.campaign.sceneAmount)) return {"DEBUG state mutation / script invocation; excludes normal progression evidence", rejectAction("Invalid scene")};
    int x = command.x == -1 ? runtime.state.campaign.scenes[scene].EntranceX : command.x;
    int y = command.y == -1 ? runtime.state.campaign.scenes[scene].EntranceY : command.y;
    if (!(x >= 0 && x < 64 && y >= 0 && y < 64)) return {"DEBUG state mutation / script invocation; excludes normal progression evidence", rejectAction("Invalid coordinates")};
    if (!(command.role >= 0 && command.role < runtime.state.campaign.roleCount)) return {"DEBUG state mutation / script invocation; excludes normal progression evidence", rejectAction("Invalid role")};
    if (!(command.field >= -1 && command.field < static_cast<int>(std::size(runtime.state.campaign.roles[0].Data)) && command.value >= -32768 &&
                command.value <= 32767)) return {"DEBUG state mutation / script invocation; excludes normal progression evidence", rejectAction("Invalid role field/value")};
    if (!(command.script >= -1 && command.script < static_cast<int>(runtime.content.scriptOffsets.size()))) return {"DEBUG state mutation / script invocation; excludes normal progression evidence", rejectAction("Invalid script")};
    runtime.exploration.setScene(scene);
    runtime.control.location = 1;
    runtime.exploration.setScenePosition(x, y);
    runtime.exploration.setCamera(x, y);
    runtime.exploration.resetJumpGuard();
    if (command.field >= 0) ScriptCampaignAccess(runtime.campaign).role(command.role).Data[command.field] = command.value;
    if (command.script >= 0) invokeScript({command.script});
    return {};
}
bool validAimTarget(const BattleView& game, int x, int y, int range)
{
    return x >= 0 && x < 64 && y >= 0 && y < 64 && std::abs(x - game.state.battle.battleCursorX) + std::abs(y - game.state.battle.battleCursorY) <= range && game.state.battle.battleField[3][x][y] >= 0;
}


} // namespace kysppc
