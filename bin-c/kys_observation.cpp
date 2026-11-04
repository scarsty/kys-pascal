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
struct SceneScope
{
    int previous = CurScene;
    explicit SceneScope(int scene) { CurScene = scene; }
    ~SceneScope() { CurScene = previous; }
};
} // namespace

RoleObservation InspectRole(int id, bool raw)
{
    Require(id >= 0 && id < RoleCount, "Invalid role ID");
    const auto &role = Rrole[id];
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
        if (role.Magic[slot] > 0 && role.Magic[slot] < MagicCount)
            result.magic.push_back(
                {slot, role.Magic[slot], Name(Rmagic[role.Magic[slot]].Name), role.MagLevel[slot] / 100 + 1, role.MagLevel[slot]});
    if (raw) result.data = Fields(role.Data);
    return result;
}

ActiveRulesObservation InspectActiveRules()
{
    auto info = DescribeGameRules();
    return {info.profile, info.progression, info.combat, info.growthMode, info.growthMaxPriority};
}

RulesObservation InspectRules()
{
    auto info = DescribeGameRules();
    RulesObservation result{info.profile,
                            info.progression,
                            info.combat,
                            HasConfigurableGrowth() ? 3 : 2,
                            MAX_LEVEL,
                            MAX_HP,
                            MAX_MP,
                            MAX_PHYSICAL_POWER,
                            info.cumulativeExperience ? "cumulative" : "deduct_per_level",
                            info.batchGrowth ? "once_per_level_batch" : "once_per_level",
                            MIN_KNOWLEDGE,
                            LIFE_HURT,
                            POISON_HURT};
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
        info.levelStatCaps ? decltype(result.level_stat_caps)(*info.levelStatCaps) : decltype(result.level_stat_caps)(Fields(MaxProList));
    result.scope = "Progression, HP/MP damage, poison, hidden weapons, medicine, detox and rest. AI, movement, item/book/event rules and "
                   "starting data retain remake behavior.";
    return result;
}

std::vector<InventoryEntry> InspectInventory()
{
    std::vector<InventoryEntry> result;
    for (const auto &entry : RItemList)
        if (entry.Number >= 0 && entry.Amount > 0) result.push_back({entry.Number, Name(Ritem[entry.Number].Name), entry.Amount});
    return result;
}

BattleObservation InspectBattleState()
{
    BattleObservation result{CurrentBattle, Name(WarSta.Name), BattleRound, BattleResult, WarSta.ExpGot};
    for (int index = 0; index < BRoleAmount; ++index)
    {
        const auto &actor = Brole[index];
        const auto &role = Rrole[actor.rnum];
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

BattleInspection InspectBattle(int actor, int x, int y, int radius)
{
    Require(Where == 2, "Battle inspection requires an active battle");
    Require(actor >= 0 && actor < BRoleAmount && !Brole[actor].Dead, "Choose a living battle actor index");
    if (x == -1) x = Brole[actor].X;
    if (y == -1) y = Brole[actor].Y;
    Require(x >= 0 && x < 64 && y >= 0 && y < 64 && radius >= 0 && radius <= 10, "Battle coordinates/radius out of range");
    BattleInspection result{};
    result.battle = InspectBattleState();
    result.actor = actor;
    result.role = InspectRole(Brole[actor].rnum);
    result.center = {x, y};
    result.radius = radius;
    for (const auto &tile : ReachableBattleTiles(actor)) result.reachable.push_back({tile.x, tile.y, tile.cost});
    for (int nx = std::max(0, x - radius); nx <= std::min(63, x + radius); ++nx)
        for (int ny = std::max(0, y - radius); ny <= std::min(63, y + radius); ++ny)
            result.tiles.push_back({nx, ny, BField[0][nx][ny], BField[1][nx][ny], BField[2][nx][ny]});
    const auto &role = Rrole[Brole[actor].rnum];
    for (int slot = 0; slot < 10; ++slot)
        if (role.Magic[slot] > 0 && role.Magic[slot] < MagicCount)
        {
            const auto &magic = Rmagic[role.Magic[slot]];
            int level = role.MagLevel[slot] / 100 + 1;
            auto rule = BattleRules().inspectMagic(&role, magic, level);
            auto action = EvaluateBattleAction(actor, {BattleAction::Attack, -1, -1, slot}, false);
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

SceneObservation InspectScene(int id, bool inactive, int x, int y)
{
    if (id == -1) id = CurScene;
    Require(id >= 0 && id < SceneAmount, "Invalid scene ID");
    const auto &scene = Rscene[id];
    SceneObservation result{id,
                            Name(scene.Name),
                            scene.EnCondition,
                            CheckCanEnter(id),
                            {scene.EntranceX, scene.EntranceY},
                            {scene.MainEntranceY1, scene.MainEntranceX1},
                            {},
                            scene.JumpScene,
                            {scene.JumpX1, scene.JumpY1},
                            {scene.JumpX2, scene.JumpY2}};
    for (int index = 0; index < 3; ++index) result.exits[index] = {scene.ExitX[index], scene.ExitY[index]};
    for (int slot = 0; slot < 200; ++slot)
    {
        const auto &event = DData[id][slot];
        if (!inactive && event[2] <= 0 && event[3] <= 0 && event[4] <= 0 && event[5] <= 0) continue;
        SceneEventObservation entry{slot, {event[10], event[9]}, {}, event[0], event[2], event[3], event[4], event[5]};
        for (int nx = 0; nx < 64; ++nx)
            for (int ny = 0; ny < 64; ++ny)
                if (SData[id][3][nx][ny] == slot) entry.tiles.push_back({nx, ny});
        if (inactive) entry.raw = Fields(event);
        result.events.push_back(std::move(entry));
    }
    if (x != -1 || y != -1)
    {
        Require(x >= 0 && x < 64 && y >= 0 && y < 64, "Tile coordinates must be 0..63");
        SceneScope scope(id);
        SceneTileObservation tile{};
        tile.xy = {x, y};
        tile.data_xy = {y, x};
        tile.keyboard_passable = CanWalkInScene(x, y);
        for (int layer = 0; layer < 6; ++layer) tile.layers[layer] = SData[id][layer][x][y];
        result.tile = std::move(tile);
    }
    return result;
}

WorldObservation InspectWorld(int x, int y, int radius)
{
    if (x == -1) x = Mx;
    if (y == -1) y = My;
    Require(x >= 0 && x < 480 && y >= 0 && y < 480 && radius >= 0 && radius <= 3, "World coordinates/radius out of range");
    WorldObservation result{{x, y}, {y, x}};
    for (int nx = std::max(0, x - radius); nx <= std::min(479, x + radius); ++nx)
        for (int ny = std::max(0, y - radius); ny <= std::min(479, y + radius); ++ny)
            result.tiles.push_back({{nx, ny},
                                    {ny, nx},
                                    Earth[nx][ny],
                                    Building[nx][ny],
                                    {BuildX[nx][ny], BuildY[nx][ny]},
                                    Entrance[nx][ny],
                                    WorldTilePassable(nx, ny)});
    return result;
}

SearchObservation SearchRecords(const RecordQuery &query)
{
    Require(query.offset >= 0 && query.limit > 0 && query.limit <= 100, "Use offset >= 0 and limit 1..100");
    SearchObservation result{{}, 0, query.offset, query.limit};
    int count = query.kind == RecordKind::Scene  ? SceneAmount
                : query.kind == RecordKind::Item ? ItemCount
                : query.kind == RecordKind::Role ? RoleCount
                                                 : MagicCount;
    for (int id = 0; id < count; ++id)
    {
        std::string name = query.kind == RecordKind::Scene  ? Name(Rscene[id].Name)
                           : query.kind == RecordKind::Item ? Name(Ritem[id].Name)
                           : query.kind == RecordKind::Role ? Name(Rrole[id].Name)
                                                            : Name(Rmagic[id].Name);
        if ((query.id >= 0 && id != query.id) || (!query.query.empty() && name.find(query.query) == std::string::npos)) continue;
        if (result.total++ < query.offset || result.results.size() >= query.limit) continue;
        if (query.id < 0)
        {
            result.results.emplace_back(RecordSummary{id, name});
            continue;
        }
        if (query.kind == RecordKind::Role)
        {
            result.results.emplace_back(InspectRole(id, true));
            continue;
        }
        if (query.kind == RecordKind::Scene)
        {
            result.results.emplace_back(InspectScene(id));
            continue;
        }
        if (query.kind == RecordKind::Item)
        {
            const auto &item = Ritem[id];
            ItemObservation entry{id,         name,      Name(item.Introduction), Name(item.Name1), item.ItemType, OwnedItemQuantity(id),
                                  item.Magic, item.User, Fields(item.Data)};
            for (unsigned char character : item.Name) entry.name_bytes.push_back(character);
            for (int role : TeamList)
                if (role >= 0) entry.eligibility.push_back({role, CanEquip(role, id)});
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
            const auto &magic = Rmagic[id];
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
            auto info = BattleRules().inspectMagic(nullptr, magic, 1);
            if (info.staminaPerStrike) entry.stamina_cost_per_strike = info.staminaPerStrike;
            if (info.staminaPerAction) entry.stamina_cost_per_action = info.staminaPerAction;
            if (info.reportsEffectiveLevel) entry.mp_cost_uses_cached_hp_tier = info.usesCachedTier;
            for (int level = 0; level < 10; ++level)
                entry.levels.push_back({level + 1, magic.Attack[level], magic.MoveDistance[level], magic.AttDistance[level],
                                        BattleRules().inspectMagic(nullptr, magic, level + 1).mpCost, magic.AddMP[level],
                                        magic.HurtMP[level]});
            result.results.emplace_back(std::move(entry));
        }
    }
    return result;
}

AuditObservation AuditGameData()
{
    AuditObservation result;
    for (int id = 0; id < ItemCount; ++id)
    {
        auto name = Name(Ritem[id].Name);
        if (name.find_first_of("\r\n\t") != std::string::npos) result.item_name_control_characters.push_back({id, name});
    }
    for (int scene = 0; scene < SceneAmount; ++scene)
    {
        SceneScope scope(scene);
        int x = Rscene[scene].EntranceX, y = Rscene[scene].EntranceY;
        if (x < 0 || x >= 64 || y < 0 || y >= 64)
            result.entry_candidates.push_back({scene, Name(Rscene[scene].Name), {x, y}, "out of bounds"});
        else if (!CanWalkInScene(x, y))
            result.entry_candidates.push_back({scene,
                                               Name(Rscene[scene].Name),
                                               {x, y},
                                               "entry tile blocked; investigate triggers and exits before classifying",
                                               SData[scene][1][x][y],
                                               SData[scene][3][x][y]});
        for (int slot = 0; slot < 200; ++slot)
            for (int trigger = 2; trigger <= 4; ++trigger)
                if (DData[scene][slot][trigger] >= static_cast<int>(KIdx.size()))
                    result.invalid_script_references.push_back({scene, slot, trigger, DData[scene][slot][trigger]});
    }
    return result;
}

ScriptObservation InspectScript(int id, int offset, int limit, bool includeText)
{
    Require(id >= 0 && id < static_cast<int>(KIdx.size()), "Invalid script ID");
    Require(offset >= 0 && limit > 0 && limit <= 100, "offset >= 0; limit 1..100");
    int begin = id ? KIdx[id - 1] : 0, end = KIdx[id];
    Require(begin >= 0 && end >= begin && end <= static_cast<int>(KDef.size()) && (end - begin) % 2 == 0, "Invalid script byte range");
    std::vector<int16_t> words((end - begin) / 2);
    std::memcpy(words.data(), KDef.data() + begin, end - begin);
    ScriptObservation result{id, offset};
    for (int pc = 0; pc < static_cast<int>(words.size());)
    {
        int opcode = words[pc], width = opcode < 0 ? 1 : opcode < static_cast<int>(EventWidths.size()) ? EventWidths[opcode] : 0;
        Require(width > 0 && pc + width <= static_cast<int>(words.size()), "Malformed script instruction");
        if (result.total++ >= offset && result.instructions.size() < limit)
        {
            ScriptInstruction instruction{pc, opcode, {words.begin() + pc + 1, words.begin() + pc + width}};
            if (opcode == 1 && includeText) instruction.text = ReadTalk(words[pc + 1]);
            result.instructions.push_back(std::move(instruction));
        }
        pc += width;
    }
    return result;
}

BattleTurnDecision InspectBattleTurn(int actor)
{
    BattleTurnDecision result{};
    result.actor = actor;
    result.title = "Battle " + std::to_string(CurrentBattle) + " " + Name(WarSta.Name) + " round " + std::to_string(BattleRound) +
                   " actor " + Name(Rrole[Brole[actor].rnum].Name);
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
        auto info = EvaluateBattleAction(actor, {kind}, false);
        result.actions.push_back({name, info.available, info.reason, info.range, info.minimumStamina});
    }
    return result;
}

StateObservation ObserveGame(bool loaded, bool debug, bool legacyLineage)
{
    StateObservation result;
    result.loaded = loaded;
    result.debug_enabled = debug;
    result.legacy_checkpoint_lineage = legacyLineage;
    if (!result.loaded) return result;
    result.where = Where;
    result.scene = CurScene;
    result.scene_name = CurScene >= 0 ? cp950toutf8(Rscene[CurScene].Name, sizeof(Rscene[CurScene].Name)) : "";
    result.xy = Where == 0 ? Coordinates{Mx, My} : Coordinates{Sx, Sy};
    result.data_xy = {result.xy[1], result.xy[0]};
    result.face = Where == 0 ? MFace : SFace;
    result.world_xy = {Mx, My};
    result.world_face = MFace;
    result.in_ship = InShip;
    result.ship_xy = {ShipY, ShipX};
    for (int role : TeamList)
        if (role >= 0)
        {
            auto member = InspectRole(role);
            member.next_level_exp = NextLevelExperience(Rrole[role]);
            result.party.push_back(std::move(member));
        }
    result.inventory = InspectInventory();
    result.rng_state = GameRandomState;
    result.active_rules = InspectActiveRules();
    if (Where == 2) result.battle = InspectBattleState();
    return result;
}

ChangeBaseline ObserveChangeBaseline()
{
    ChangeBaseline result;
    for (int id = 0; id < RoleCount; ++id)
        result.roles.emplace_back(std::begin(Rrole[id].Data), std::end(Rrole[id].Data));
    for (int id = 0; id < ItemCount; ++id) result.quantities.push_back(OwnedItemQuantity(id));
    for (int scene = 0; scene < SceneAmount; ++scene)
        for (int slot = 0; slot < 200; ++slot)
        {
            std::array<int16_t, 11> event;
            std::copy(std::begin(DData[scene][slot]), std::end(DData[scene][slot]), event.begin());
            result.events.push_back(event);
        }
    return result;
}
StateChanges InspectChanges(const ChangeBaseline& before)
{
    StateChanges result;
    for (int id = 0; id < ItemCount && id < static_cast<int>(before.quantities.size()); ++id)
        if (OwnedItemQuantity(id) != before.quantities[id])
            result.items.push_back({id, Name(Ritem[id].Name), before.quantities[id], OwnedItemQuantity(id), OwnedItemQuantity(id) - before.quantities[id]});
    for (int id = 0; id < RoleCount && id < static_cast<int>(before.roles.size()); ++id)
    {
        RoleChange change{id, Name(Rrole[id].Name)};
        for (int field = 0; field < static_cast<int>(std::size(Rrole[id].Data)); ++field)
            if (Rrole[id].Data[field] != before.roles[id][field])
                change.fields.push_back({field, before.roles[id][field], Rrole[id].Data[field]});
        if (!change.fields.empty()) result.roles.push_back(std::move(change));
    }
    for (int scene = 0; scene < SceneAmount; ++scene)
        for (int slot = 0; slot < 200; ++slot)
        {
            int index = scene * 200 + slot;
            if (index < static_cast<int>(before.events.size()) &&
                !std::equal(before.events[index].begin(), before.events[index].end(), DData[scene][slot]))
                result.events.push_back({scene, slot, {std::begin(DData[scene][slot]), std::end(DData[scene][slot])}});
        }
    return result;
}
BattleEffectBaseline ObserveBattleEffect(int actor, const BattleCommand& command)
{
    int target = command.x >= 0 && command.y >= 0 ? BField[2][command.x][command.y] : -1;
    BattleEffectBaseline result{Brole[actor].rnum, target >= 0 ? Brole[target].rnum : -1};
    for (int index = 0; index < BRoleAmount; ++index) result.roles.push_back(InspectRole(Brole[index].rnum, true));
    if (result.target >= 0) result.targetBefore = InspectRole(result.target);
    return result;
}
BattleEffect InspectBattleEffect(const BattleEffectBaseline& baseline, const BattleCommand& command)
{
    auto before = std::find_if(baseline.roles.begin(), baseline.roles.end(),
                               [&](const auto &role) { return role.id == baseline.role; });
    static constexpr const char *actions[] = {"move", "attack", "poison", "detox",   "medicine",  "item",    "wait", "status",
                                              "rest", "auto",   "cancel", "ai_turn", "ai_battle", "special", "none"};
    BattleEffect effect{
        actions[static_cast<int>(command.action)], command.item, baseline.role, *before, InspectRole(baseline.role), baseline.targetBefore};
    effect.before.data.reset();
    if (command.action == BattleAction::Item) effect.action = Ritem[command.item].ItemType == 3 ? "consume" : "hidden_weapon";
    if (baseline.target >= 0) effect.target_after = InspectRole(baseline.target);
    for (int index = 0; index < BRoleAmount; ++index)
    {
        auto old = std::find_if(baseline.roles.begin(), baseline.roles.end(),
                                [&](const auto &role) { return role.id == Brole[index].rnum; });
        auto now = InspectRole(Brole[index].rnum, true);
        if (old != baseline.roles.end() && old->data != now.data)
        {
            auto previous = *old;
            previous.data.reset();
            now.data.reset();
            effect.affected.push_back({index, now.id, std::move(previous), std::move(now)});
        }
    }
    return effect;
}
