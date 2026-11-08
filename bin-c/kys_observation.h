#pragma once

#include "kys_game.h"
#include <array>
#include <map>
#include <optional>
#include <string>
#include <variant>
#include <vector>

namespace kysppc
{
struct GameView;
struct BattleCommandResolvedEvent;
struct TRole;

// Value observations of the live game. These contain no mutable records,
// frontend state, or serialization-library types.
using Coordinates = std::array<int, 2>;

struct RoleSkills
{
    int medicine, detox, use_poison, poison_resistance, fist, sword, knife, unusual, hidden_weapon, knowledge;
};
struct LearnedMagic
{
    int slot, id;
    std::string name;
    int level, proficiency;
};
struct RoleObservation
{
    int id;
    std::string name;
    int level;
    Coordinates hp, mp;
    int mp_type, stamina, injury, poison, attack, defence, speed, ethics, repute, aptitude, exp;
    Coordinates equipment;
    int practice_book, book_exp;
    RoleSkills skills;
    std::vector<LearnedMagic> magic;
    std::optional<int> next_level_exp;
    std::optional<std::vector<int>> data;
};
struct ActiveRulesObservation
{
    std::string profile, progression, combat;
    std::optional<std::string> growth_mode, growth_max_priority;
};
struct RulesObservation
{
    std::string profile, progression, combat;
    int revision, max_level, max_hp, max_mp, max_stamina;
    std::string xp_mode, growth_roll;
    int min_knowledge, life_hurt, poison_hurt;
    std::optional<std::string> growth_mode, growth_max_priority;
    std::optional<std::vector<int>> xp_thresholds;
    std::optional<int> hp_growth_factor, mp_growth_factor, attack_growth_factor, speed_growth_factor, defence_growth_factor;
    std::variant<std::string, std::vector<int>> level_stat_caps;
    std::string scope;
};
struct InventoryEntry
{
    int id;
    std::string name;
    int quantity;
};
struct BattleActorObservation
{
    int index, role;
    std::string name;
    int team;
    Coordinates xy;
    int face, dead, hp, mp, stamina, injury, poison, step;
};
struct BattleObservation
{
    int id;
    std::string name;
    int round, result, exp_pool;
    std::vector<BattleActorObservation> actors;
};
struct StateObservation
{
    bool loaded = false;
    int where = 0, scene = -1;
    std::string scene_name;
    Coordinates xy{}, data_xy{};
    int face = 0;
    Coordinates world_xy{};
    int world_face = 0, in_ship = 0;
    Coordinates ship_xy{};
    std::vector<RoleObservation> party;
    std::vector<InventoryEntry> inventory;
    uint32_t rng_state = 0;
    bool debug_enabled = false;
    ActionResult save_availability;
    ActiveRulesObservation active_rules;
    std::optional<BattleObservation> battle;
};
struct SceneEventObservation
{
    int slot;
    Coordinates xy;
    std::vector<Coordinates> tiles;
    int blocking, talk, item, step, sprite;
    std::optional<std::vector<int>> raw;
};
struct SceneTileObservation
{
    Coordinates xy, data_xy;
    std::array<int, 6> layers;
    std::array<std::string, 6> layer_names{"ground", "building", "decoration", "event", "height", "building_height"};
    bool keyboard_passable;
};
struct SceneObservation
{
    int id;
    std::string name;
    int entry_condition;
    bool can_enter;
    Coordinates entry_xy, world_data_xy;
    std::array<Coordinates, 3> exits;
    int jump_scene;
    Coordinates jump_xy, jump_landing_xy;
    std::vector<SceneEventObservation> events;
    std::optional<SceneTileObservation> tile;
};
struct WorldTileObservation
{
    Coordinates xy, data_xy;
    int earth, building;
    Coordinates build_xy;
    int entrance_scene;
    bool keyboard_passable;
};
struct WorldObservation
{
    Coordinates xy, data_xy;
    std::vector<WorldTileObservation> tiles;
};
struct MagicActionObservation
{
    int slot, id;
    std::string name;
    int level, area_type, move_distance, attack_distance, mp_cost, minimum_stamina;
    bool available;
    std::string reason, shape, targeting;
    std::optional<int> effective_level;
    std::optional<bool> mp_cost_uses_cached_hp_tier;
};
struct BattleInspection
{
    BattleObservation battle;
    int actor;
    RoleObservation role;
    std::vector<MagicActionObservation> magic;
    std::array<std::string, 3> reachable_columns{"x", "y", "movement_cost"};
    std::vector<std::array<int, 3>> reachable;
    std::array<std::string, 5> tile_columns{"x", "y", "ground", "building", "occupant_actor"};
    std::vector<std::array<int, 5>> tiles;
    Coordinates center;
    int radius;
    std::string rules = "Movement/terrain from native CalCanSelect. Building>0 blocks movement; occupant -1 is empty. Low MP permits "
                        "native weak attacks. Targeting uses native x/y.";
};
struct ItemRequirements
{
    int role, mp_type, max_mp, attack, speed, poison, medicine, detox, fist, sword, knife, unusual, hidden_weapon, aptitude;
};
struct ItemPractice
{
    int base_exp, craft_exp, material;
    std::vector<int> crafted_items, material_amounts;
};
struct RoleEligibility
{
    int role;
    bool can_equip;
};
struct ItemObservation
{
    int id;
    std::string name, description, alias;
    int type, quantity, magic, user;
    std::vector<int> data, name_bytes;
    std::vector<RoleEligibility> eligibility;
    ItemRequirements requirements;
    ItemPractice practice;
    std::map<std::string, int> effects;
};
struct MagicLevelObservation
{
    int level, attack, move_distance, attack_distance, mp_cost, add_mp, hurt_mp;
};
struct MagicObservation
{
    int id;
    std::string name;
    std::vector<int> data;
    int type, hurt_type, area_type;
    std::string shape, targeting;
    int base_mp_cost, minimum_stamina, poison;
    std::optional<int> stamina_cost_per_strike, stamina_cost_per_action;
    std::optional<bool> mp_cost_uses_cached_hp_tier;
    std::vector<MagicLevelObservation> levels;
};
struct RecordSummary
{
    int id;
    std::string name;
};
using RecordObservation = std::variant<RecordSummary, RoleObservation, SceneObservation, ItemObservation, MagicObservation>;
// Heterogeneous observations have no ordering. Make that visible to generic
// reflection without instantiating std::variant's unconstrained operator<.
bool operator<(const RecordObservation&, const RecordObservation&) = delete;
enum class RecordKind
{
    Item,
    Scene,
    Role,
    Magic
};
struct RecordQuery
{
    RecordKind kind = RecordKind::Item;
    std::string query;
    int id = -1, offset = 0, limit = 30;
};
struct SearchObservation
{
    std::vector<RecordObservation> results;
    int total = 0, offset = 0, limit = 30;
};
struct EntryAudit
{
    int scene;
    std::string name;
    Coordinates xy;
    std::string reason;
    std::optional<int> building, event;
};
struct ScriptReference
{
    int scene, slot, trigger, script;
};
struct ItemNameAudit
{
    int item;
    std::string name;
};
struct AuditObservation
{
    std::vector<ItemNameAudit> item_name_control_characters;
    std::vector<EntryAudit> entry_candidates;
    std::vector<ScriptReference> invalid_script_references;
};
struct ScriptInstruction
{
    int pc, opcode;
    std::vector<int> args;
    std::optional<std::string> text;
};
struct ScriptObservation
{
    int script, offset, total = 0;
    std::vector<ScriptInstruction> instructions;
};
struct FieldChange
{
    int field, before, after;
};
struct RoleChange
{
    int id;
    std::string name;
    std::vector<FieldChange> fields;
};
struct ItemChange
{
    int id;
    std::string name;
    int before, after, delta;
};
struct EventChange
{
    int scene, slot;
    std::vector<int> after;
};
struct StateChanges
{
    std::vector<ItemChange> items;
    std::vector<RoleChange> roles;
    std::vector<EventChange> events;
};
struct BattleRoleEffect
{
    int actor_index, role;
    RoleObservation before, after;
};
struct BattleEffect
{
    std::string action;
    int item, actor;
    RoleObservation before, after;
    std::optional<RoleObservation> target_before, target_after;
    std::vector<BattleRoleEffect> affected;
};
struct BattleActionOption
{
    std::string action;
    bool available;
    std::string reason;
    int range, minimum_stamina;
};
struct BattleTurnDecision
{
    std::string kind = "battle_turn", title;
    int actor;
    std::vector<std::string> options{"Native AI: this turn", "Rest", "Native AI: battle"};
    bool cancel_allowed = false;
    std::vector<BattleActionOption> actions;
    std::string manual = "Use battle_action for a shared game command";
};

RoleObservation inspectRole(const GameView& game, int id, bool raw = false);
RoleObservation inspectRole(const GameView& game, int id, const TRole& role, bool raw = false);
RulesObservation inspectRules(const GameView& game);
ActiveRulesObservation inspectActiveRules(const GameView& game);
std::vector<InventoryEntry> inspectInventory(const GameView& game);
BattleObservation inspectBattleState(const GameView& game);
BattleInspection inspectBattle(const GameView& game, int actor, int x = -1, int y = -1, int radius = 5);
SceneObservation inspectScene(const GameView& game, int scene = -1, bool inactive = false, int x = -1, int y = -1);
WorldObservation inspectWorld(const GameView& game, int x = -1, int y = -1, int radius = 1);
SearchObservation searchRecords(const GameView& game, const RecordQuery &query);
AuditObservation auditGameData(const GameView& game);
ScriptObservation inspectScript(const GameView& game, int id, int offset = 0, int limit = 20, bool includeText = false);
BattleTurnDecision inspectBattleTurn(const GameView& game, int actor);

StateObservation observeGame(const GameView& game, bool loaded, bool debug);
struct ChangeBaseline
{
    std::vector<std::vector<int16_t>> roles;
    std::vector<int> quantities;
    std::vector<std::array<int16_t, 11>> events;
};
ChangeBaseline observeChangeBaseline(const GameView& game);
StateChanges inspectChanges(const GameView& game, const ChangeBaseline& before);
BattleEffect inspectBattleEffect(const GameView& game, const BattleCommandResolvedEvent& event);

} // namespace kysppc
