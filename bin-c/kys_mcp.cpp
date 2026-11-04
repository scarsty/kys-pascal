#include "kys_failure_reporting.h"
#include "kys_runtime.h"
// Native stdio MCP frontend: typed requests, returned decisions and presentation output.
#include "kys_save.h"
#include "kys_mcp_json.h"
#include "kys_frontend.h"
#include "kys_character.h"
#include "kys_text.h"
#include <format>
#include <type_traits>
#include <iostream>

namespace fs = std::filesystem;

struct ChoiceDecision
{
    std::string kind = "choice", title;
    std::vector<std::string> options;
    bool cancel_allowed;
};
struct NumberDecision
{
    std::string kind = "number";
    int minimum, maximum, initial;
};
struct TextDecision
{
    std::string kind = "text", title, initial;
    bool cancel_allowed = true;
};
struct TargetDecision
{
    std::string kind = "target";
    int actor, range, area, radius;
    bool cancel_allowed = true;
};
struct RosterOption
{
    int slot, bit, role;
    std::string name;
};
struct RosterDecision
{
    std::string kind = "party", title = "Select battle roster: index is the sum of slot bits";
    std::vector<RosterOption> available;
    int available_mask = 0, minimum = 1, maximum = 0;
};
using PendingDecision =
    std::variant<std::monostate, ChoiceDecision, NumberDecision, TextDecision, TargetDecision, RosterDecision, BattleTurnDecision>;
struct TextMessage
{
    int head;
    std::string text;
};
struct ActionResponse
{
    JsonValue state;
    std::vector<TextMessage> messages;
    std::vector<BattleEffect> effects;
    StateChanges changes;
    std::vector<std::array<int, 3>> trace;
    std::string trace_format = "[script, word_offset, opcode]; last 160 instructions";
    JsonValue action_result;
    std::optional<std::string> error;
    std::optional<bool> execution_failed;
};

template <> struct glz::meta<ActionStatus>
{
    static constexpr auto value = glz::enumerate(
        "completed", ActionStatus::Completed, "rejected", ActionStatus::Rejected,
        "blocked", ActionStatus::Blocked, "canceled", ActionStatus::Canceled,
        "interrupted", ActionStatus::Interrupted, "no_effect", ActionStatus::NoEffect);
};

// Explicit metadata avoids MSVC instantiating comparisons for vector<variant>
// during aggregate reflection. Glaze still owns the complete JSON encoding.
template <> struct glz::meta<SearchObservation>
{
    static constexpr auto value =
        glz::object(&SearchObservation::results, &SearchObservation::total, &SearchObservation::offset, &SearchObservation::limit);
};

class Session final : public GameFrontend
{
    Game ownedGame;
    GameRuntime& game = GameAccess::runtime(ownedGame);
    GameSaveStore saves;
    fs::path mod;
    bool contentLoaded = false, debug = false, executionFailed = false;
    ChangeBaseline before;
    std::string error;
    JsonValue result;
    std::vector<std::array<int, 3>> trace;
    std::vector<TextMessage> messages;
    std::vector<BattleEffect> actionEffects;

    PendingDecision decision() const
    {
        const auto& state = ownedGame.state();
        const auto& script = state.scriptContinuation;
        if (script.decision)
            return ChoiceDecision{"choice", script.decision->title, script.decision->options, script.decision->cancelAllowed};
        if (script.number) return NumberDecision{"number", script.number->minimum, script.number->maximum, script.number->initial};
        if (script.text) return TextDecision{"text", script.text->title, script.text->initial};
        if (script.aim) return TargetDecision{"target", script.aim->actor, script.aim->range, 0, 0};
        if (state.characterCreation)
        {
            const auto& creation = *state.characterCreation;
            if (creation.stage == CharacterCreationStage::Name) return TextDecision{"text", "請輸入主角之姓名", creation.name};
            if (creation.stage == CharacterCreationStage::Stats)
                return ChoiceDecision{"choice", "Accept starting stats", creation.fixedStats ? std::vector<std::string>{"Accept"}
                    : std::vector<std::string>{"Reroll", "Accept"}, false};
        }
        if (const auto roster = ownedGame.battleRoster())
        {
            RosterDecision result;
            for (const auto& entry : roster->entries)
            {
                result.available_mask |= 1 << entry.slot;
                result.available.push_back({entry.slot, 1 << entry.slot, entry.role, entry.name});
            }
            result.maximum = result.available_mask;
            return result;
        }
        if (state.battleControl && state.battleControl->stage == BattleControlStage::Command)
            return InspectBattleTurn(game, state.battleControl->actor);
        return std::monostate{};
    }
    uint64_t backendDecisionId() const
    {
        const auto& state = ownedGame.state();
        const auto& script = state.scriptContinuation;
        if (script.decision) return script.decision->id;
        if (script.number) return script.number->id;
        if (script.text) return script.text->id;
        if (script.aim) return script.aim->id;
        if (state.characterCreation && (state.characterCreation->stage == CharacterCreationStage::Name ||
            state.characterCreation->stage == CharacterCreationStage::Stats)) return state.characterCreation->decision;
        if (const auto roster = ownedGame.battleRoster()) return roster->id;
        if (state.battleControl && state.battleControl->stage == BattleControlStage::Command) return state.battleControl->decision;
        return 0;
    }
    uint64_t decisionId() const
    {
        const auto& state = ownedGame.state();
        const auto& script = state.scriptContinuation;
        const uint64_t kind = script.decision ? 1 : script.number ? 2 : script.text ? 3 : script.aim ? 4 :
            state.characterCreation && state.characterCreation->stage == CharacterCreationStage::Name ? 5 :
            state.characterCreation && state.characterCreation->stage == CharacterCreationStage::Stats ? 6 :
            ownedGame.battleRoster() ? 7 : state.battleControl && state.battleControl->stage == BattleControlStage::Command ? 8 : 0;
        // Correlate the wire reply with both its typed decision and backend ID.
        // This projection owns no pending state; Game still validates the reply.
        return kind ? backendDecisionId() * 16 + kind : 0;
    }
    uint64_t answerId(const JsonValue& args) const
    {
        if (args.contains("decision_id") && static_cast<uint64_t>(integer(args, "decision_id")) != decisionId()) return 0;
        return backendDecisionId();
    }
    JsonValue state() const
    {
        auto observation = ownedGame.observe();
        observation.debug_enabled = debug;
        auto value = toJson(observation);
        auto prompt = toJson(decision());
        if (!prompt.is_null()) prompt["decision_id"] = decisionId();
        value["pending"] = std::move(prompt);
        value["automatic_work"] = HasAutomaticWork(ownedGame.state());
        return value;
    }
    JsonValue response()
    {
        ActionResponse response{state(), std::move(messages), std::move(actionEffects), InspectChanges(game, before), std::move(trace)};
        response.action_result = result;
        if (!error.empty()) response.error = error;
        if (executionFailed) response.execution_failed = true;
        auto out = toJson(response);
        messages.clear(); trace.clear(); actionEffects.clear();
        before = ObserveChangeBaseline(game);
        return out;
    }
    JsonValue refuse(const std::string& reason)
    {
        result = toJson(RejectAction(reason));
        return response();
    }
    void collect(std::vector<PresentationEvent> events)
    {
        for (const auto& value : events)
            std::visit([&](const auto& event) {
                using T = std::decay_t<decltype(event)>;
                if constexpr (std::is_same_v<T, DialogueEvent>) text(event.text, event.head);
                else if constexpr (std::is_same_v<T, IntroductionEvent>) text(event.text);
                else if constexpr (std::is_same_v<T, ScriptInstructionEvent>) instruction(event.script, event.pc, event.opcode);
                else if constexpr (std::is_same_v<T, BattleCommandResolvedEvent>) actionEffects.push_back(InspectBattleEffect(game, event));
                else if constexpr (std::is_same_v<T, ItemChangeEvent>) text(std::format("item {} {} {:+d}", event.item, event.name, event.amount));
                else if constexpr (std::is_same_v<T, PartySkillEffectEvent>)
                    text(std::format("{} {} {:+d}", cp950toutf8(event.role.Name, sizeof(event.role.Name)),
                        event.skill == PartySkill::Medicine ? "生命" : "解毒", event.amount));
                else if constexpr (std::is_same_v<T, RoleProgressEvent>)
                    text(std::format("role {} progress {} {} {}", event.roleId, static_cast<int>(event.kind), event.amount, event.item));
                else if constexpr (std::is_same_v<T, GameOverEvent>) text("勝敗乃兵家常事，但是…… 地球上又多了一失蹤人口");
            }, value);
    }
    void drain(unsigned budget = 250000)
    {
        collect(ownedGame.advanceAutomatic({0}).events);
        while (budget && HasAutomaticWork(ownedGame.state()))
        {
            auto advanced = ownedGame.advanceAutomatic({std::min(budget, 256u)});
            collect(std::move(advanced.events));
            if (!advanced.work) break;
            budget -= advanced.work;
        }
    }
    template<class Operation> JsonValue perform(Operation operation, unsigned budget = 250000)
    {
        if (executionFailed) return refuse("Native execution failed; load an explicit save or restart");
        before = ObserveChangeBaseline(game);
        error.clear(); result = JsonValue{};
        messages.clear(); trace.clear(); actionEffects.clear();
        try
        {
            auto outcome = operation();
            const bool accepted = [&] {
                if constexpr (requires { outcome.outcome; }) return outcome.outcome.accepted;
                else return outcome.accepted;
            }();
            if (accepted) drain(budget);
            result = toJson(outcome);
        }
        catch (const std::exception& failure)
        {
            error = failure.what();
            executionFailed = true;
        }
        return response();
    }
    JsonValue submit(const GameAction& action)
    {
        return perform([&] { return ownedGame.beginAction(action); });
    }
    JsonValue resume(const JsonValue& args)
    {
        const auto& state = ownedGame.state();
        const auto& script = state.scriptContinuation;
        const auto id = answerId(args);
        if (script.decision)
            return args.contains("key") ? submit(AnswerScriptKey{id, integer(args, "key")})
                : submit(AnswerScriptChoice{id, integer(args, "index")});
        if (script.number) return submit(AnswerScriptNumber{id, integer(args, "index")});
        if (script.aim) return submit(AnswerScriptAim{id, integer(args, "x"), integer(args, "y"), integer(args, "index", 0) == -1});
        if (script.text || (state.characterCreation && state.characterCreation->stage == CharacterCreationStage::Name))
        {
            const int selection = integer(args, "index", 0);
            require(selection == -1 || args.contains("text") || args.contains("index"),
                "Provide text or explicitly accept the initial text with index=0");
            const auto initial = script.text ? script.text->initial : state.characterCreation->name;
            const auto name = string(args, "text", initial);
            return script.text ? submit(AnswerScriptText{id, name, selection == -1}) : submit(AnswerCharacterName{id, name, selection == -1});
        }
        if (state.characterCreation && state.characterCreation->stage == CharacterCreationStage::Stats)
        {
            const int index = integer(args, "index");
            const bool fixed = state.characterCreation->fixedStats;
            if (index < 0 || index > (fixed ? 0 : 1)) return refuse("Invalid starting stats option");
            return submit(AnswerStartingStats{id, fixed || index == 1});
        }
        if (ownedGame.battleRoster()) return submit(AnswerBattleRoster{id, integer(args, "index")});
        if (state.battleControl && state.battleControl->stage == BattleControlStage::Command)
        {
            const int index = integer(args, "index");
            if (index < 0 || index > 2) return refuse("Invalid battle option");
            const BattleAction actions[]{BattleAction::AiTurn, BattleAction::Rest, BattleAction::AiBattle};
            return submit(SubmitBattleAction{id, BattleCommand{actions[index]}});
        }
        return refuse("No pending choice");
    }

  public:
    Session(const fs::path& modPath, bool allowDebug, const fs::path& savePath, bool allowLegacy)
        : saves(savePath, allowLegacy), mod(modPath), debug(allowDebug)
    {
        // Temporary sink while legacy presentation calls are extracted. No input
        // callback keeps gameplay alive; all choices are returned by Game.
        game.frontend = this;
    }
    ~Session() { game.frontend = nullptr; }
    void text(const std::string& value, int head = -1) override { messages.push_back({head, value}); }
    void instruction(int script, int pc, int opcode) override
    {
        if (trace.size() >= 160) trace.erase(trace.begin());
        trace.push_back({script, pc, opcode});
    }
    int choose(const std::string&, const std::vector<std::string>&, bool) override { throw std::runtime_error("Unexpected legacy choice input"); }
    int number(int, int, int) override { throw std::runtime_error("Unexpected legacy number input"); }
    bool inputText(std::string&) override { throw std::runtime_error("Unexpected legacy text input"); }
    bool aim(int, int, int, int, int&, int&) override { throw std::runtime_error("Unexpected legacy aim input"); }
    int roster(const std::vector<int>&, const std::vector<std::string>&) override { throw std::runtime_error("Unexpected legacy roster input"); }
    BattleCommand battleCommand(GameRuntime&, int) override { throw std::runtime_error("Unexpected legacy battle input"); }

    JsonValue call(const std::string& method, const JsonValue& args)
    {
        if (method == "state") return state();
        if (method == "new_game")
        {
            const auto seed = static_cast<uint32_t>(integer(args, "seed", 1));
            if (ownedGame.state().campaignStarted || HasAutomaticWork(ownedGame.state()) || NeedsGameInput(ownedGame.state()))
                return refuse("A game is already loaded; load a save or restart the process");
            if (!contentLoaded) { InitializeGameFiles(game, mod); contentLoaded = true; }
            return submit(BeginNewGameAction{seed});
        }
        if (!contentLoaded) return refuse("Call new_game first");
        if (method == "choose") return resume(args);
        if (method == "rules") return toJson(InspectRules(game));
        if (method == "search")
        {
            static const std::map<std::string, RecordKind> kinds{
                {"item", RecordKind::Item}, {"scene", RecordKind::Scene}, {"role", RecordKind::Role}, {"magic", RecordKind::Magic}};
            const auto kind = string(args, "kind", "item");
            require(kinds.contains(kind), "kind must be item/scene/role/magic");
            return toJson(SearchRecords(game, {kinds.at(kind), string(args, "query"), integer(args, "id"), integer(args, "offset", 0), integer(args, "limit", 30)}));
        }
        if (method == "inspect_battle")
        {
            const int actor = ownedGame.state().battleControl ? ownedGame.state().battleControl->actor : 0;
            return toJson(InspectBattle(game, integer(args, "actor", actor), integer(args, "x"), integer(args, "y"), integer(args, "radius", 5)));
        }
        if (method == "inspect_scene") return toJson(InspectScene(game, integer(args, "scene"), integer(args, "include_inactive", 0) != 0, integer(args, "x"), integer(args, "y")));
        if (method == "inspect_world") return toJson(InspectWorld(game, integer(args, "x"), integer(args, "y"), integer(args, "radius", 1)));
        if (method == "audit") return toJson(AuditGameData(game));
        if (method == "inspect_script") return toJson(InspectScript(game, integer(args, "id"), integer(args, "offset", 0), integer(args, "limit", 20), integer(args, "include_text", 0) != 0));
        if (method == "item_choices") return toJson(ownedGame.itemChoices(integer(args, "item")));
        if (method == "party_choices")
        {
            const auto action = string(args, "action");
            require(action == "medicine" || action == "detox", "action must be medicine/detox");
            return toJson(ownedGame.partySkillChoices(action == "medicine" ? PartySkill::Medicine : PartySkill::Detox));
        }
        if (method == "checkpoint")
        {
            const auto action = string(args, "action");
            require(action == "save" || action == "load", "action must be save/load");
            if (executionFailed && action != "load") return refuse("Native execution failed; load an explicit save or restart");
            if (action == "save" && !ownedGame.saveAvailability().accepted) return refuse(ownedGame.saveAvailability().reason);
            auto checkpoint = saves.checkpoint(game, string(args, "label"), action == "load");
            checkpoint.state.debug_enabled = debug;
            if (action == "load" && checkpoint.outcome.accepted)
            {
                executionFailed = false; error.clear();
                collect(ownedGame.advanceAutomatic({0}).events);
                before = ObserveChangeBaseline(game);
            }
            return toJson(checkpoint);
        }
        if (method == "battle_action")
        {
            if (!ownedGame.state().battleControl || ownedGame.state().battleControl->stage != BattleControlStage::Command)
                return refuse("Wait for a player battle turn");
            static const std::map<std::string, BattleAction> actions = {
                {"move", BattleAction::Move}, {"attack", BattleAction::Attack}, {"poison", BattleAction::Poison},
                {"medicine", BattleAction::Medicine}, {"detox", BattleAction::Detox}, {"consume", BattleAction::Item},
                {"hidden_weapon", BattleAction::Item}, {"wait", BattleAction::Wait}, {"rest", BattleAction::Rest},
                {"cancel", BattleAction::Cancel}, {"special", BattleAction::Special}};
            const auto action = string(args, "action");
            require(actions.contains(action), "Unknown battle action");
            return submit(SubmitBattleAction{answerId(args), BattleCommand{actions.at(action), integer(args, "x"), integer(args, "y"), integer(args, "magic_slot"), integer(args, "item")}});
        }
        if (method == "advance")
        {
            const int budget = integer(args, "instructions", 2048);
            require(budget >= 1 && budget <= 250000, "instructions must be 1..250000");
            return perform([] { return ActionResult{}; }, static_cast<unsigned>(budget));
        }
        if (method == "navigate")
        {
            const int x = integer(args, "x"), y = integer(args, "y");
            return perform([&] { return NavigateGame(game, x, y); });
        }
        if (method == "step")
        {
            const int direction = integer(args, "direction"), count = integer(args, "count", 1);
            return perform([&] { return StepGame(game, direction, count); });
        }
        if (method == "face")
        {
            const int direction = integer(args, "direction");
            return perform([&] { return FacingResult{direction, ownedGame.beginAction(FaceAction{direction})}; });
        }
        if (method == "interact")
        {
            const int slot = integer(args, "slot"), item = integer(args, "item");
            return perform([&] { return InteractWithEvent(game, slot, item); });
        }
        if (method == "travel")
        {
            const int scene = integer(args, "scene");
            return perform([&] { return TravelGame(game, scene); });
        }
        if (method == "use_item")
        {
            const UseItemAction action{integer(args, "item"), integer(args, "recipient"), jsonBoolean(args, "replace_existing"), jsonBoolean(args, "accept_transformation")};
            return perform([&] { return ItemResult{action.item, ownedGame.beginAction(action)}; });
        }
        if (method == "party_action")
        {
            const auto action = string(args, "action");
            require(action == "medicine" || action == "detox", "action must be medicine/detox");
            const UsePartySkillAction command{action == "medicine" ? PartySkill::Medicine : PartySkill::Detox, integer(args, "actor"), integer(args, "recipient")};
            return perform([&] { return PartyActionResult{action, "shared complete party command", ownedGame.beginAction(command)}; });
        }
        if (method == "dismiss")
        {
            const int role = integer(args, "role");
            return perform([&] { return DismissPartyMember(game, role); });
        }
        if (method == "debug")
        {
            if (!debug) return refuse("Restart with --debug to enable explicit shortcuts");
            const DebugCommand command{integer(args, "scene"), integer(args, "x"), integer(args, "y"), integer(args, "role", 0), integer(args, "field"), integer(args, "value", 0), integer(args, "script")};
            return perform([&] { return ExecuteDebugCommand(game, command); });
        }
        throw std::runtime_error("Unknown tool: " + method);
    }
};

JsonValue schema(std::initializer_list<std::pair<const std::string, JsonValue>> fields)
{
    return obj({{"type", "object"}, {"properties", obj(fields)}, {"additionalProperties", false}});
}

JsonValue tools()
{
    JsonValue num = obj({{"type", "integer"}}), str = obj({{"type", "string"}}), flag = obj({{"type", "boolean"}});
    JsonArray out;
    auto add = [&](const char *n, const char *d, JsonValue s) {
        out.push_back(obj({{"name", n}, {"description", d}, {"inputSchema", s}}));
    };
    add("new_game", "Start native character generation and opening event. Deterministic seed; mod directory is supplied on command line.",
        schema({{"seed", num}}));
    add("state", "Compact native state, party stats, inventory, pending decision and battle roster.", schema({}));
    add("advance", "Advance bounded automatic backend work without choosing an answer. Use when state.automatic_work is true.", schema({{"instructions", num}}));
    add("rules",
        "Read active progression/combat profiles, caps, XP thresholds and growth rules. Configuration is in mod kysmod.ini [rules].",
        schema({}));
    add("search",
        "Find IDs by exact CP950 decoded name substring. kind=item/scene/role/magic. Specify id for raw fields, item effects and "
        "requirements, equipment eligibility. Paginated.",
        schema({{"kind", str}, {"query", str}, {"id", num}, {"offset", num}, {"limit", num}}));
    add("inspect_scene",
        "Sparse event slots, actual map tiles, script IDs, gates, entries/exits/jumps. Optional x,y adds one tile's six layers and "
        "keyboard passability; include_inactive=1 adds raw records. Native xy axes; data_xy swaps for guide/editor.",
        schema({{"scene", num}, {"include_inactive", num}, {"x", num}, {"y", num}}));
    add("inspect_world",
        "Read world tiles around internal x,y (default current), radius0..3 (default1). Shows terrain, building anchor, actual entrance "
        "scene and native keyboard passability without moving or changing ship state.",
        schema({{"x", num}, {"y", num}, {"radius", num}}));
    add("inspect_battle",
        "Read active battle terrain/occupancy, legal native reachable tiles with movement costs and selected actor skills/current magic "
        "ranges. actor defaults to pending actor; x,y center defaults to actor; radius0..10(default5). Does not advance turns or RNG.",
        schema({{"actor", num}, {"x", num}, {"y", num}, {"radius", num}}));
    add("navigate",
        "Walk to internal x,y. World uses native keyboard passability (0..479); scenes use native path/height rules (0..63). Stops on "
        "entries, step triggers, exits and jumps. Check reached.",
        schema({{"x", num}, {"y", num}}));
    add("step",
        "Native keyboard steps, count 1..100 (default 1). direction 0=x-1, 1=y+1, 2=y-1, 3=x+1. Scene keyboard uses native passability "
        "without mouse-path height filtering. Stops on events/transitions/obstacles.",
        schema({{"direction", num}, {"count", num}}));
    add("face",
        "Face direction 0=x-1,1=y+1,2=y-1,3=x+1 without pathfinding. Then interact with slot omitted to test current-facing dispatch.",
        schema({{"direction", num}}));
    add("interact",
        "With slot: walk adjacent to actual event map tile, face it and dispatch native talk/owned-item trigger, stopping on intervening "
        "events. Omit slot: dispatch from current position/facing without navigation. item optional. Script IDs are not event slots.",
        schema({{"slot", num}, {"item", num}}));
    add("travel",
        "Find and walk a native world path to scene ID's actual reachable entrance, then use native CheckEntrance. Keeps "
        "approach/facing/terrain, entry gate, spawn and step event. May stop at another entrance on the route; check reached.",
        schema({{"scene", num}}));
    add("choose",
        "Resume suspended native input: index for menus/numbers/roster bitmasks, text for name entry, x/y for targets. index=-1 cancels "
        "where allowed. Battle offers native AI turn/rest/whole battle; combat, losses, experience and books use native calculations.",
        schema({{"index", num}, {"text", str}, {"x", num}, {"y", num}, {"key", num}, {"decision_id", num}}));
    add("battle_action",
        "Act at a pending battle_turn using native move/attack/medicine/detox/poison/consume/hidden_weapon/wait/rest/cancel/special. "
        "Internal x,y target; magic_slot from party.magic[].slot for attack, item ID for consume/hidden_weapon. For area_type=1 aim at an "
        "adjacent cardinal direction, not a distant enemy; search magic ID exposes ranges/costs. Movement preserves remaining turn. Party "
        "selection uses choose(index=bitmask), e.g. slots 0,2 -> 5.",
        schema({{"action", str}, {"x", num}, {"y", num}, {"magic_slot", num}, {"item", num}, {"decision_id", num}}));
    add("item_choices", "Read eligible item recipients, replacement consent and character transformation requirements without starting an action.", schema({{"item", num}}));
    add("party_choices", "Read party members available for a complete medicine/detox command without starting an action.", schema({{"action", str}}));
    add("use_item", "Submit a complete item command. Supply recipient role ID for equipment, books or consumables; explicit booleans confirm requirements from item_choices. Story items enter native scripts.",
        schema({{"item", num}, {"recipient", num}, {"replace_existing", flag}, {"accept_transformation", flag}}));
    add("party_action", "Submit a complete medicine/detox command with actor and recipient role IDs from party_choices.",
        schema({{"action", str}, {"actor", num}, {"recipient", num}}));
    add("dismiss", "Dismiss a party member through the native mod leave event.", schema({{"role", num}}));
    add("checkpoint",
        "Save/load all mutations and RNG. Backend-approved idle world/scene only; an active event or pending answer blocks saving. Cache holds12 labels; --save-dir retains unlimited "
        "labels. Current saves retain owned state and RNG; V1/V2 imports require --allow-legacy-checkpoints. "
        "Label uses ASCII letters/digits/underscore/hyphen.",
        schema({{"action", str}, {"label", str}}));
    add("audit",
        "Read-only current-data audit for control characters in item names, blocked/invalid entry candidates and invalid event script "
        "references. Candidates need investigation.",
        schema({}));
    add("inspect_script",
        "Read native event bytecode without executing it. Paginated instructions with word offset/opcode/args. include_text=1 expands "
        "dialogue for guide comparisons. Negative terminators may have other branch blocks after them.",
        schema({{"id", num}, {"offset", num}, {"limit", num}, {"include_text", num}}));
    add("debug",
        "Explicit opt-in debug shortcut; requires --debug. Teleport, mutate a role Data[field], or invoke a script. Result marks evidence "
        "as debug.",
        schema({{"scene", num}, {"x", num}, {"y", num}, {"role", num}, {"field", num}, {"value", num}, {"script", num}}));
    const std::map<std::string, std::vector<std::string>> required = {
        {"battle_action", {"action"}}, {"party_action", {"action", "actor", "recipient"}}, {"navigate", {"x", "y"}},
        {"step", {"direction"}},       {"face", {"direction"}},      {"travel", {"scene"}},
        {"item_choices", {"item"}}, {"party_choices", {"action"}}, {"use_item", {"item"}},        {"dismiss", {"role"}},        {"checkpoint", {"action", "label"}},
        {"inspect_script", {"id"}}};
    for (auto &tool : out)
    {
        if (required.contains(string(tool, "name")))
        {
            tool["inputSchema"]["required"] = toJson(required.at(string(tool, "name")));
        }
    }
    return out;
}

int main(int argc, char **argv)
{
    ConfigureNativeFailureReporting();
    try
    {
        bool debug = false, allowLegacy = false;
        fs::path mod = fs::current_path(), saves;
        for (int i = 1; i < argc; ++i)
        {
            std::string a = argv[i];
            if (a == "--debug")
            {
                debug = true;
            }
            else if (a == "--allow-legacy-checkpoints")
            {
                allowLegacy = true;
            }
            else if (a == "--mod" && i + 1 < argc)
            {
                mod = fs::absolute(argv[++i]);
            }
            else if (a == "--save-dir" && i + 1 < argc)
            {
                saves = fs::absolute(argv[++i]);
            }
            else
            {
                throw std::runtime_error("Usage: kys_mcp [--mod DIRECTORY] [--save-dir DIRECTORY] [--debug] [--allow-legacy-checkpoints]");
            }
        }
        Session session(mod, debug, saves, allowLegacy);
        std::string line;
        while (std::getline(std::cin, line))
        {
            JsonValue request;
            auto parse = glz::read_json(request, line);
            JsonValue id;
            if (parse)
            {
                std::cout << dump(obj(
                                 {{"jsonrpc", "2.0"}, {"id", JsonValue{}}, {"error", obj({{"code", -32700}, {"message", "Parse error"}})}}))
                          << std::endl;
                continue;
            }
            if (!request.is_object())
            {
                std::cout << dump(obj({{"jsonrpc", "2.0"},
                                       {"id", JsonValue{}},
                                       {"error", obj({{"code", -32600}, {"message", "Invalid request"}})}}))
                          << std::endl;
                continue;
            }
            if (request.contains("id"))
            {
                id = request["id"];
            }
            else
            {
                continue;
            }
            try
            {
                auto method = string(request, "method");
                JsonValue result;
                if (method == "initialize")
                {
                    result = obj({{"protocolVersion", "2024-11-05"},
                                  {"capabilities", obj({{"tools", obj({})}})},
                                  {"serverInfo", obj({{"name", "kys-pascal-c"}, {"version", "0.3.0"}})},
                                  {"instructions",
                                   "Use new_game first; complete world/list gameplay files are required. Coordinates use native x/y; "
                                   "data_xy swaps to guide/editor. Decisions suspend native stacks; choose explicitly. Save before "
                                   "one-shot choices. travel uses native world approach and entrance; check reached for interruptions. "
                                   "step/face and interact without slot expose direct controls. inspect_battle exposes terrain/reachable "
                                   "tiles and skills for manual tactics. party_action exposes native out-of-battle medicine/detox. V1/V2 "
                                   "checkpoints require explicit legacy import; lineage remains visible. No graphics are initialized."}});
                }
                else if (method == "ping")
                {
                    result = obj({});
                }
                else if (method == "tools/list")
                {
                    result = obj({{"tools", tools()}});
                }
                else if (method == "tools/call")
                {
                    require(request.contains("params") && request["params"].is_object(), "Missing params");
                    auto &p = request["params"];
                    auto n = string(p, "name");
                    JsonValue args = p.contains("arguments") ? p["arguments"] : obj({});
                    require(args.is_object(), "arguments must be object");
                    JsonValue value;
                    bool failed = false;
                    try
                    {
                        bool known = false;
                        auto catalog = tools();
                        for (auto &tool : catalog.get_array())
                        {
                            if (string(tool, "name") == n)
                            {
                                known = true;
                                auto &s = tool["inputSchema"];
                                if (s.contains("required"))
                                {
                                    for (auto &key : s["required"].get_array())
                                    {
                                        require(args.contains(key.as<std::string>()),
                                                "Missing required argument: " + key.as<std::string>());
                                    }
                                }
                                for (auto &[key, v] : args.get_object())
                                {
                                    require(s["properties"].contains(key), "Unknown argument: " + key);
                                }
                                break;
                            }
                        }
                        require(known, "Unknown tool: " + n);
                        value = session.call(n, args);
                        failed = value.is_object() && value.contains("error");
                    }
                    catch (const std::exception &e)
                    {
                        value = obj({{"error", e.what()}});
                        failed = true;
                    }
                    result = obj({{"content", arr({obj({{"type", "text"}, {"text", dump(value)}})})}, {"isError", failed}});
                }
                else
                {
                    throw std::runtime_error("Unknown method");
                }
                std::cout << dump(obj({{"jsonrpc", "2.0"}, {"id", id}, {"result", result}})) << std::endl;
            }
            catch (const std::exception &e)
            {
                std::cout << dump(obj({{"jsonrpc", "2.0"}, {"id", id}, {"error", obj({{"code", -32602}, {"message", e.what()}})}}))
                          << std::endl;
            }
        }
    }
    catch (const std::exception &e)
    {
        std::cerr << e.what() << std::endl;
        return 1;
    }
}
