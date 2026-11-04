#include "kys_save_payload.h"
#include "kys_queries.h"
#include "kys_runtime.h"
#include "kys_observation.h"
#include "kys_type.h"
#include "kys_engine.h"
#include "kys_event.h"
#include "kys_main.h"
#include "kys_rules.h"
#include "kys_script.h"
#include <algorithm>
#include <cstring>
#include <stdexcept>

namespace
{
void Require(bool condition, const char *reason)
{
    if (!condition) throw std::runtime_error(reason);
}
template <size_t Size> std::string Name(const char (&field)[Size])
{
    return cp950toutf8(field, static_cast<int>(std::find(field, field + Size, '\0') - field));
}
template <class Range> std::vector<int> Fields(const Range &values)
{
    return {std::begin(values), std::end(values)};
}

const char *Shape(int area)
{
    static constexpr const char *names[] = {"point", "cardinal_line", "self_cross", "target_square"};
    return area >= 0 && area < 4 ? names[area] : "unknown";
}
const char *Targeting(int area)
{
    static constexpr const char *descriptions[] = {
        "Point: aim a tile within Manhattan move_distance.", "Cardinal line: aim an adjacent direction tile; line length is move_distance.",
        "Self-centered cross: four cardinal arms of length move_distance; diagonal tiles excluded. Omit x/y.",
        "Square: aim within Manhattan move_distance; square radius is attack_distance around the aim tile."};
    return area >= 0 && area < 4 ? descriptions[area] : "Unknown native attack area.";
}
} // namespace

RoleObservation InspectRole(const GameRuntime& game, int id, bool raw)
{
    Require(id >= 0 && id < game.state.RoleCount, "Invalid role ID");
    return InspectRole(game, id, game.state.Rrole[id], raw);
}

RoleObservation InspectRole(const GameRuntime& game, int id, const TRole& role, bool raw)
{
    RoleObservation result{id,
                           Name(role.Name),
                           role.Level,
                           {role.CurrentHP, role.MaxHP},
                           {role.CurrentMP, role.MaxMP},
                           role.MPType,
                           role.PhyPower,
                           role.Hurt,
                           role.Poison,
                           role.Attack,
                           role.Defence,
                           role.Speed,
                           role.Ethics,
                           role.Repute,
                           role.Aptitude,
                           role.Exp,
                           {role.Equip[0], role.Equip[1]},
                           role.PracticeBook,
                           role.ExpForBook,
                           {role.Medicine, role.MedPoi, role.UsePoi, role.DefPoi, role.Fist, role.Sword, role.Knife, role.Unusual,
                            role.HidWeapon, role.Knowledge}};
    for (int slot = 0; slot < 10; ++slot)
        if (role.Magic[slot] > 0 && role.Magic[slot] < game.state.MagicCount) result.magic.push_back(
                {slot, role.Magic[slot], Name(game.state.Rmagic[role.Magic[slot]].Name), role.MagLevel[slot] / 100 + 1, role.MagLevel[slot]});
    if (raw) result.data = Fields(role.Data);
    return result;
}

ActiveRulesObservation InspectActiveRules(const GameRuntime& game)
{
    auto info = DescribeGameRules(game);
    return {info.profile, info.progression, info.combat, info.growthMode, info.growthMaxPriority};
}

RulesObservation InspectRules(const GameRuntime& game)
{
    auto info = DescribeGameRules(game);
    RulesObservation result{info.profile,
                            info.progression,
                            info.combat,
                            HasConfigurableGrowth(game) ? 3 : 2,
                            game.content.MAX_LEVEL,
                            game.content.MAX_HP,
                            game.content.MAX_MP,
                            game.content.MAX_PHYSICAL_POWER,
                            info.cumulativeExperience ? "cumulative" : "deduct_per_level",
                            info.batchGrowth ? "once_per_level_batch" : "once_per_level",
                            game.content.MIN_KNOWLEDGE,
                            game.content.LIFE_HURT,
                            game.content.POISON_HURT};
    if (info.growth)
    {
        result.growth_mode = info.growthMode;
        result.growth_max_priority = info.growthMaxPriority;
        result.xp_thresholds = Fields(info.xpThresholds);
        result.hp_growth_factor = info.growth->hp;
        result.mp_growth_factor = info.growth->mp;
        result.attack_growth_factor = info.growth->attack;
        result.speed_growth_factor = info.growth->speed;
        result.defence_growth_factor = info.growth->defence;
    }
    result.level_stat_caps =
        info.levelStatCaps ? decltype(result.level_stat_caps)(*info.levelStatCaps) : decltype(result.level_stat_caps)(Fields(game.content.MaxProList));
    result.scope = "Progression, HP/MP damage, poison, hidden weapons, medicine, detox and rest. AI, movement, item/book/event rules and "
                   "starting data retain remake behavior.";
    return result;
}

std::vector<InventoryEntry> InspectInventory(const GameRuntime& game)
{
    std::vector<InventoryEntry> result;
    for (const auto &entry : game.state.RItemList)
        if (entry.Number >= 0 && entry.Amount > 0) result.push_back({entry.Number, Name(game.state.Ritem[entry.Number].Name), entry.Amount});
    return result;
}

BattleObservation InspectBattleState(const GameRuntime& game)
{
    BattleObservation result{game.state.CurrentBattle, Name(game.state.WarSta.Name), game.state.BattleRound, game.state.BattleResult, game.state.WarSta.ExpGot};
    for (int index = 0; index < game.state.BRoleAmount; ++index)
    {
        const auto &actor = game.state.Brole[index];
        const auto &role = game.state.Rrole[actor.rnum];
        result.actors.push_back({index,
                                 actor.rnum,
                                 Name(role.Name),
                                 actor.Team,
                                 {actor.X, actor.Y},
                                 actor.Face,
                                 actor.Dead,
                                 role.CurrentHP,
                                 role.CurrentMP,
                                 role.PhyPower,
                                 role.Hurt,
                                 role.Poison,
                                 actor.Step});
    }
    return result;
}

BattleInspection InspectBattle(const GameRuntime& game, int actor, int x, int y, int radius)
{
    Require(game.state.Where == 2, "Battle inspection requires an active battle");
    Require(actor >= 0 && actor < game.state.BRoleAmount && !game.state.Brole[actor].Dead, "Choose a living battle actor index");
    if (x == -1) x = game.state.Brole[actor].X;
    if (y == -1) y = game.state.Brole[actor].Y;
    Require(x >= 0 && x < 64 && y >= 0 && y < 64 && radius >= 0 && radius <= 10, "Battle coordinates/radius out of range");
    BattleInspection result{};
    result.battle = InspectBattleState(game);
    result.actor = actor;
    result.role = InspectRole(game, game.state.Brole[actor].rnum);
    result.center = {x, y};
    result.radius = radius;
    for (const auto &tile : ReachableBattleTiles(game, actor)) result.reachable.push_back({tile.x, tile.y, tile.cost});
    for (int nx = std::max(0, x - radius); nx <= std::min(63, x + radius); ++nx)
        for (int ny = std::max(0, y - radius); ny <= std::min(63, y + radius); ++ny)
            result.tiles.push_back({nx, ny, game.state.BField[0][nx][ny], game.state.BField[1][nx][ny], game.state.BField[2][nx][ny]});
    const auto &role = game.state.Rrole[game.state.Brole[actor].rnum];
    for (int slot : LearnedMagicSlots(game.state, game.state.Brole[actor].rnum))
        {
            const auto &magic = game.state.Rmagic[role.Magic[slot]];
            int level = role.MagLevel[slot] / 100 + 1;
            auto rule = BattleRules(game).inspectMagic(&role, magic, level);
            auto action = EvaluateBattleAction(game, actor, {BattleAction::Attack, -1, -1, slot}, false);
            MagicActionObservation entry{slot,
                                         role.Magic[slot],
                                         Name(magic.Name),
                                         level,
                                         magic.AttAreaType,
                                         action.range,
                                         action.radius,
                                         action.mpCost,
                                         action.minimumStamina,
                                         action.available,
                                         action.reason,
                                         Shape(magic.AttAreaType),
                                         Targeting(magic.AttAreaType)};
            if (rule.reportsEffectiveLevel)
            {
                entry.effective_level = rule.effectiveLevel;
                entry.mp_cost_uses_cached_hp_tier = rule.usesCachedTier;
            }
            result.magic.push_back(std::move(entry));
        }
    return result;
}

SceneObservation InspectScene(const GameRuntime& game, int id, bool inactive, int x, int y)
{
    if (id == -1) id = game.state.CurScene;
    Require(id >= 0 && id < game.state.SceneAmount, "Invalid scene ID");
    const auto &scene = game.state.Rscene[id];
    SceneObservation result{id,
                            Name(scene.Name),
                            scene.EnCondition,
                            CheckCanEnter(game, id),
                            {scene.EntranceX, scene.EntranceY},
                            {scene.MainEntranceY1, scene.MainEntranceX1},
                            {},
                            scene.JumpScene,
                            {scene.JumpX1, scene.JumpY1},
                            {scene.JumpX2, scene.JumpY2}};
    for (int index = 0; index < 3; ++index) result.exits[index] = {scene.ExitX[index], scene.ExitY[index]};
    for (int slot = 0; slot < 200; ++slot)
    {
        const auto &event = game.state.DData[id][slot];
        if (!inactive && event[2] <= 0 && event[3] <= 0 && event[4] <= 0 && event[5] <= 0) continue;
        SceneEventObservation entry{slot, {event[10], event[9]}, {}, event[0], event[2], event[3], event[4], event[5]};
        for (int nx = 0; nx < 64; ++nx)
            for (int ny = 0; ny < 64; ++ny)
                if (game.state.SData[id][3][nx][ny] == slot) entry.tiles.push_back({nx, ny});
        if (inactive) entry.raw = Fields(event);
        result.events.push_back(std::move(entry));
    }
    if (x != -1 || y != -1)
    {
        Require(x >= 0 && x < 64 && y >= 0 && y < 64, "Tile coordinates must be 0..63");
        SceneTileObservation tile{};
        tile.xy = {x, y};
        tile.data_xy = {y, x};
        tile.keyboard_passable = SceneTilePassable(game, id, x, y);
        for (int layer = 0; layer < 6; ++layer) tile.layers[layer] = game.state.SData[id][layer][x][y];
        result.tile = std::move(tile);
    }
    return result;
}

WorldObservation InspectWorld(const GameRuntime& game, int x, int y, int radius)
{
    if (x == -1) x = game.state.Mx;
    if (y == -1) y = game.state.My;
    Require(x >= 0 && x < 480 && y >= 0 && y < 480 && radius >= 0 && radius <= 3, "World coordinates/radius out of range");
    WorldObservation result{{x, y}, {y, x}};
    for (int nx = std::max(0, x - radius); nx <= std::min(479, x + radius); ++nx)
        for (int ny = std::max(0, y - radius); ny <= std::min(479, y + radius); ++ny)
            result.tiles.push_back({{nx, ny},
                                    {ny, nx},
                                    game.content.Earth[nx][ny],
                                    game.content.Building[nx][ny],
                                    {game.content.BuildX[nx][ny], game.content.BuildY[nx][ny]},
                                    game.content.Entrance[nx][ny],
                                    WorldTilePassable(game, nx, ny)});
    return result;
}

SearchObservation SearchRecords(const GameRuntime& game, const RecordQuery &query)
{
    Require(query.offset >= 0 && query.limit > 0 && query.limit <= 100, "Use offset >= 0 and limit 1..100");
    SearchObservation result{{}, 0, query.offset, query.limit};
    int count = query.kind == RecordKind::Scene  ? game.state.SceneAmount
                : query.kind == RecordKind::Item ? game.state.ItemCount
                : query.kind == RecordKind::Role ? game.state.RoleCount
                                                 : game.state.MagicCount;
    for (int id = 0; id < count; ++id)
    {
        std::string name = query.kind == RecordKind::Scene  ? Name(game.state.Rscene[id].Name)
                           : query.kind == RecordKind::Item ? Name(game.state.Ritem[id].Name)
                           : query.kind == RecordKind::Role ? Name(game.state.Rrole[id].Name)
                                                            : Name(game.state.Rmagic[id].Name);
        if ((query.id >= 0 && id != query.id) || (!query.query.empty() && name.find(query.query) == std::string::npos)) continue;
        if (result.total++ < query.offset || result.results.size() >= query.limit) continue;
        if (query.id < 0)
        {
            result.results.emplace_back(RecordSummary{id, name});
            continue;
        }
        if (query.kind == RecordKind::Role)
        {
            result.results.emplace_back(InspectRole(game, id, true));
            continue;
        }
        if (query.kind == RecordKind::Scene)
        {
            result.results.emplace_back(InspectScene(game, id));
            continue;
        }
        if (query.kind == RecordKind::Item)
        {
            const auto &item = game.state.Ritem[id];
            ItemObservation entry{id,         name,      Name(item.Introduction), Name(item.Name1), item.ItemType, OwnedItemQuantity(game, id),
                                  item.Magic, item.User, Fields(item.Data)};
            for (unsigned char character : item.Name) entry.name_bytes.push_back(character);
            for (int role : game.state.TeamList)
                if (role >= 0) entry.eligibility.push_back({role, CanEquip(game, role, id)});
            entry.requirements = {item.OnlyPracRole, item.NeedMPType,   item.NeedMP,        item.NeedAttack,  item.NeedSpeed,
                                  item.NeedUsePoi,   item.NeedMedicine, item.NeedMedPoi,    item.NeedFist,    item.NeedSword,
                                  item.NeedKnife,    item.NeedUnusual,  item.NeedHidWeapon, item.NeedAptitude};
            entry.practice = {item.NeedExp, item.NeedExpForItem, item.NeedMaterial, Fields(item.GetItem), Fields(item.NeedMatAmount)};
            for (int effect = 0; effect < 23; ++effect)
                if (item.Data[45 + effect]) entry.effects[ItemEffectNames[effect]] = item.Data[45 + effect];
            result.results.emplace_back(std::move(entry));
        }
        else
        {
            const auto &magic = game.state.Rmagic[id];
            MagicObservation entry{id,
                                   name,
                                   Fields(magic.Data),
                                   magic.MagicType,
                                   magic.HurtType,
                                   magic.AttAreaType,
                                   Shape(magic.AttAreaType),
                                   Targeting(magic.AttAreaType),
                                   magic.NeedMP,
                                   10,
                                   magic.Poison};
            auto info = BattleRules(game).inspectMagic(nullptr, magic, 1);
            if (info.staminaPerStrike) entry.stamina_cost_per_strike = info.staminaPerStrike;
            if (info.staminaPerAction) entry.stamina_cost_per_action = info.staminaPerAction;
            if (info.reportsEffectiveLevel) entry.mp_cost_uses_cached_hp_tier = info.usesCachedTier;
            for (int level = 0; level < 10; ++level)
                entry.levels.push_back({level + 1, magic.Attack[level], magic.MoveDistance[level], magic.AttDistance[level],
                                        BattleRules(game).inspectMagic(nullptr, magic, level + 1).mpCost, magic.AddMP[level],
                                        magic.HurtMP[level]});
            result.results.emplace_back(std::move(entry));
        }
    }
    return result;
}

AuditObservation AuditGameData(const GameRuntime& game)
{
    AuditObservation result;
    for (int id = 0; id < game.state.ItemCount; ++id)
    {
        auto name = Name(game.state.Ritem[id].Name);
        if (name.find_first_of("\r\n\t") != std::string::npos) result.item_name_control_characters.push_back({id, name});
    }
    for (int scene = 0; scene < game.state.SceneAmount; ++scene)
    {
        int x = game.state.Rscene[scene].EntranceX, y = game.state.Rscene[scene].EntranceY;
        if (x < 0 || x >= 64 || y < 0 || y >= 64)
            result.entry_candidates.push_back({scene, Name(game.state.Rscene[scene].Name), {x, y}, "out of bounds"});
        else if (!SceneTilePassable(game, scene, x, y))
            result.entry_candidates.push_back({scene,
                                               Name(game.state.Rscene[scene].Name),
                                               {x, y},
                                               "entry tile blocked; investigate triggers and exits before classifying",
                                               game.state.SData[scene][1][x][y],
                                               game.state.SData[scene][3][x][y]});
        for (int slot = 0; slot < 200; ++slot)
            for (int trigger = 2; trigger <= 4; ++trigger)
                if (game.state.DData[scene][slot][trigger] >= static_cast<int>(game.content.KIdx.size()))
                    result.invalid_script_references.push_back({scene, slot, trigger, game.state.DData[scene][slot][trigger]});
    }
    return result;
}

ScriptObservation InspectScript(GameRuntime& game, int id, int offset, int limit, bool includeText)
{
    Require(id >= 0 && id < static_cast<int>(game.content.KIdx.size()), "Invalid script ID");
    Require(offset >= 0 && limit > 0 && limit <= 100, "offset >= 0; limit 1..100");
    int begin = id ? game.content.KIdx[id - 1] : 0, end = game.content.KIdx[id];
    Require(begin >= 0 && end >= begin && end <= static_cast<int>(game.content.KDef.size()) && (end - begin) % 2 == 0, "Invalid script byte range");
    std::vector<int16_t> words((end - begin) / 2);
    std::memcpy(words.data(), game.content.KDef.data() + begin, end - begin);
    ScriptObservation result{id, offset};
    for (int pc = 0; pc < static_cast<int>(words.size());)
    {
        int opcode = words[pc], width = opcode < 0 ? 1 : opcode < static_cast<int>(EventWidths.size()) ? EventWidths[opcode] : 0;
        Require(width > 0 && pc + width <= static_cast<int>(words.size()), "Malformed script instruction");
        if (result.total++ >= offset && result.instructions.size() < limit)
        {
            ScriptInstruction instruction{pc, opcode, {words.begin() + pc + 1, words.begin() + pc + width}};
            if (opcode == 1 && includeText) instruction.text = ReadTalk(game, words[pc + 1]);
            result.instructions.push_back(std::move(instruction));
        }
        pc += width;
    }
    return result;
}

BattleTurnDecision InspectBattleTurn(const GameRuntime& game, int actor)
{
    BattleTurnDecision result{};
    result.actor = actor;
    result.title = "Battle " + std::to_string(game.state.CurrentBattle) + " " + Name(game.state.WarSta.Name) + " round " + std::to_string(game.state.BattleRound) +
                   " actor " + Name(game.state.Rrole[game.state.Brole[actor].rnum].Name);
    for (auto [name, kind] : std::initializer_list<std::pair<const char *, BattleAction>>{{"move", BattleAction::Move},
                                                                                          {"attack", BattleAction::Attack},
                                                                                          {"poison", BattleAction::Poison},
                                                                                          {"detox", BattleAction::Detox},
                                                                                          {"medicine", BattleAction::Medicine},
                                                                                          {"consume", BattleAction::Item},
                                                                                          {"wait", BattleAction::Wait},
                                                                                          {"rest", BattleAction::Rest},
                                                                                          {"cancel", BattleAction::Cancel},
                                                                                          {"special", BattleAction::Special}})
    {
        auto info = EvaluateBattleAction(game, actor, {kind}, false);
        result.actions.push_back({name, info.available, info.reason, info.range, info.minimumStamina});
    }
    return result;
}

StateObservation ObserveGame(const GameRuntime& game, bool loaded, bool debug, bool legacyLineage)
{
    StateObservation result;
    result.loaded = loaded;
    result.save_availability = EvaluateGameSave(game.state);
    result.debug_enabled = debug;
    result.legacy_checkpoint_lineage = legacyLineage;
    if (!result.loaded) return result;
    result.where = game.state.Where;
    result.scene = game.state.CurScene;
    result.scene_name = game.state.CurScene >= 0 ? cp950toutf8(game.state.Rscene[game.state.CurScene].Name, sizeof(game.state.Rscene[game.state.CurScene].Name)) : "";
    result.xy = game.state.Where == 0 ? Coordinates{game.state.Mx, game.state.My} : Coordinates{game.state.Sx, game.state.Sy};
    result.data_xy = {result.xy[1], result.xy[0]};
    result.face = game.state.Where == 0 ? game.state.MFace : game.state.SFace;
    result.world_xy = {game.state.Mx, game.state.My};
    result.world_face = game.state.MFace;
    result.in_ship = game.state.InShip;
    result.ship_xy = {game.state.ShipY, game.state.ShipX};
    for (int role : game.state.TeamList)
        if (role >= 0)
        {
            auto member = InspectRole(game, role);
            member.next_level_exp = NextLevelExperience(game, game.state.Rrole[role]);
            result.party.push_back(std::move(member));
        }
    result.inventory = InspectInventory(game);
    result.rng_state = game.state.GameRandomState;
    result.active_rules = InspectActiveRules(game);
    if (game.state.Where == 2) result.battle = InspectBattleState(game);
    return result;
}

ChangeBaseline ObserveChangeBaseline(const GameRuntime& game)
{
    ChangeBaseline result;
    for (int id = 0; id < game.state.RoleCount; ++id)
        result.roles.emplace_back(std::begin(game.state.Rrole[id].Data), std::end(game.state.Rrole[id].Data));
    for (int id = 0; id < game.state.ItemCount; ++id) result.quantities.push_back(OwnedItemQuantity(game, id));
    for (int scene = 0; scene < game.state.SceneAmount; ++scene)
        for (int slot = 0; slot < 200; ++slot)
        {
            std::array<int16_t, 11> event;
            std::copy(std::begin(game.state.DData[scene][slot]), std::end(game.state.DData[scene][slot]), event.begin());
            result.events.push_back(event);
        }
    return result;
}
StateChanges InspectChanges(const GameRuntime& game, const ChangeBaseline& before)
{
    StateChanges result;
    for (int id = 0; id < game.state.ItemCount && id < static_cast<int>(before.quantities.size()); ++id)
        if (OwnedItemQuantity(game, id) != before.quantities[id])
            result.items.push_back({id, Name(game.state.Ritem[id].Name), before.quantities[id], OwnedItemQuantity(game, id), OwnedItemQuantity(game, id) - before.quantities[id]});
    for (int id = 0; id < game.state.RoleCount && id < static_cast<int>(before.roles.size()); ++id)
    {
        RoleChange change{id, Name(game.state.Rrole[id].Name)};
        for (int field = 0; field < static_cast<int>(std::size(game.state.Rrole[id].Data)); ++field)
            if (game.state.Rrole[id].Data[field] != before.roles[id][field])
                change.fields.push_back({field, before.roles[id][field], game.state.Rrole[id].Data[field]});
        if (!change.fields.empty()) result.roles.push_back(std::move(change));
    }
    for (int scene = 0; scene < game.state.SceneAmount; ++scene)
        for (int slot = 0; slot < 200; ++slot)
        {
            int index = scene * 200 + slot;
            if (index < static_cast<int>(before.events.size()) &&
                !std::equal(before.events[index].begin(), before.events[index].end(), game.state.DData[scene][slot]))
                result.events.push_back({scene, slot, {std::begin(game.state.DData[scene][slot]), std::end(game.state.DData[scene][slot])}});
        }
    return result;
}
BattleEffect InspectBattleEffect(const GameRuntime& game, const BattleCommandResolvedEvent& event)
{
    Require(event.actor >= 0 && event.actor < static_cast<int>(event.before.size()), "Invalid resolved battle actor");
    const auto& beforeActor = event.before[event.actor];
    const auto afterActor = std::find_if(event.after.begin(), event.after.end(),
        [&](const auto& image) { return image.actor.rnum == beforeActor.actor.rnum; });
    Require(afterActor != event.after.end(), "Resolved battle lost its actor");
    static constexpr const char* actions[]{"move", "attack", "poison", "detox", "medicine", "item", "wait", "status",
        "rest", "auto", "cancel", "ai_turn", "ai_battle", "special", "none"};
    const auto& command = event.command;
    BattleEffect effect{actions[static_cast<int>(command.action)], command.item, beforeActor.actor.rnum,
        InspectRole(game, beforeActor.actor.rnum, beforeActor.role), InspectRole(game, afterActor->actor.rnum, afterActor->role)};
    if (command.action == BattleAction::Item) effect.action = event.consumable ? "consume" : "hidden_weapon";
    const auto target = std::find_if(event.before.begin(), event.before.end(), [&](const auto& image) {
        return !image.actor.Dead && image.actor.X == command.x && image.actor.Y == command.y; });
    if (target != event.before.end())
    {
        effect.target_before = InspectRole(game, target->actor.rnum, target->role);
        const auto afterTarget = std::find_if(event.after.begin(), event.after.end(),
            [&](const auto& image) { return image.actor.rnum == target->actor.rnum; });
        if (afterTarget != event.after.end()) effect.target_after = InspectRole(game, afterTarget->actor.rnum, afterTarget->role);
    }
    for (int index = 0; index < static_cast<int>(event.after.size()); ++index)
    {
        const auto& image = event.after[index];
        const auto old = std::find_if(event.before.begin(), event.before.end(),
            [&](const auto& previous) { return previous.actor.rnum == image.actor.rnum; });
        if (old != event.before.end() && std::memcmp(old->role.Data, image.role.Data, sizeof(TRole)) != 0)
            effect.affected.push_back({index, image.actor.rnum,
                InspectRole(game, old->actor.rnum, old->role), InspectRole(game, image.actor.rnum, image.role)});
    }
    return effect;
}
