# Plan: give GUI and MCP the same owned game backend

Status: implementation in progress. The live owner, explicit procedural context,
read-only query scratch, returned script frames and several input forms, returned
character creation, returned battle scheduling/partial-movement cancellation, and
a versioned owned-state JSON save contract are implemented.
The final GUI cutover, remaining GUI exploration writes, deletion of mutable
adapter access and browser verification remain open.

Native GUI/MCP builds and Dragon regressions currently pass, including ownership
isolation, both schedulers, script-word mutation, invalid/stale answers, nested
choice JSON save/load, character reroll/opening continuation, and extended script
input continuation. Backend save-availability regressions reject automatic and
pending event states without creating or overwriting storage slots. Battle turns in both schedulers now return without a blocking
input callback, retain turn-start cancellation across JSON save/load, and accept
an explicit auto-battle interruption. Movement/death playback consumes captured
events. Battle initialization, roster selection, opcode-6 return branches and
settlement now use owned stages; internal roster/combat snapshots resume their waiting
script in both schedulers. Experience, level and book/crafting presentation is
emitted as captured events. Tournament progression is retained on its script frame
and shop decisions retain the sampled shop and stocked slots; cancel, insufficient
funds and save/resume use the same submission path. The blocking battle controller
and opcode-6/58/64 handlers have been deleted. Standard battle action/effect/name/
number presentation is now emitted with frozen actors, roles, targets and cells;
animation playback retains no gameplay writes. A normal attack runs and settles
through the native backend without frontend callbacks. Scripted magic retains its
strike/return/cost stages while child choices return to the caller; scripted items
and special events also push owned frames. Internal continuation snapshot tests inside a double strike reproduce the same
RNG draws and apply the final attack cost once. Player saves remain restricted
to backend-approved idle world/scene boundaries; an active event, battle, creation
or transition blocks saving even when it has returned for input. Command result
events retain before/after participants for protocol output after simulation advances.
Opcode-50 aim now returns a typed, validated and JSON-saveable decision, including
legacy result/acceptance writes and cancellation. This continuation snapshot
capability does not make the middle of an event a player-save boundary. Battle skill execution no longer
opens a GUI target selector. Battle roster/menu/target/magic/auto-mode input now
lives in a GUI source file. Target and status cursors use local selection/effect
masks without changing Ax/Ay, script flags or BField layers; auto-mode browsing
retains local choices until one validated command applies them.
Ordinary item and party operations now accept complete commands with explicit
recipient/actor and required consent. GUI menus collect these arguments locally;
read-only queries supply eligibility and confirmations. Inventory browsing,
selection and display sorting no longer write CurItem or reorder live inventory.
Canceling a menu leaves gameplay and RNG unchanged. Story items enter the existing
owned script frames and retain the same backend save restriction.
The real seeded MCP opening/movement/save smoke and complete item/party protocol
smoke also pass, including rejected incomplete commands and exactly-once consumption.
GUI manual slots, beginning-screen loads and autosaves now use the same versioned
JSON store as MCP, including backend rechecks before capture. Slot timestamps
prefer the JSON file, and browser slots write under the persistent IDBFS mount.
Complete legacy native r/s/d files remain importable through an isolated payload:
omitted transient state starts empty, gameplay RNG starts at seed 1, and growth
metadata is preserved. Import provenance is retained by the game through subsequent
saves. Loading a current save no longer replays scene-entry events. Native cross-adapter
save/load, pending-event rejection, corrupt-file rejection and legacy-import regressions pass.
Step, facing and talk commands now enter owned backend operations. World entrances,
scene exits and linked jumps no longer invoke a GUI driver inside their mechanics.
Step/talk scripts retain event cleanup and post-script transition checks on their
owned frame, so a same-tile event finishes before an exit or jump. Destination
standing events return their decisions through scene-entry state. Busy/invalid
exploration commands reject before mutation, and convenience navigation stops
when an event or transition begins. Native regressions cover an event on an exit,
internal continuation restore, talk cleanup and a linked destination event without
frontend callbacks. MCP now submits synchronously and drains bounded backend work;
its worker, prompt condition variable and adapter-owned pending choices have been
removed. Protocol replies identify both the decision type and backend ID, and stale
replies reject without mutation. A paused event or battle can be replaced immediately
by loading an idle save. The GUI still has a temporary draining adapter, and both
adapters still need the remaining legacy presentation calls removed. Fresh content
initialization establishes inventory capacity before beginning-screen save validation.
Script mechanics now emit camera/walking/sprite animations, stat notices, extended
dialogue, drawing, palette, sound, delay and ending events. Script-visible final
sprite fields and x50 separator writes remain in backend execution. Scene animation
playback works on captured scene data and local frames; extended dialogue retains
resolved text and speaker names. MCP no longer implements a legacy frontend sink.
The `GameFrontend` interface, callback input branches and blocking `CallEvent`
driver have been deleted. GUI translation regressions now use queued SDL input on
offscreen surfaces, while backend fixtures submit and advance typed game state.
Battle output captures terrain/buildings, camera and progress-display mode as well
as participants. Unchanged captured maps share immutable storage.
The build now separates `kys_backend` from `kys_gui`; MCP links only the backend.
SDL discovery and vcpkg dependencies are conditional on `KYS_BUILD_GUI`. A fresh
native configuration with GUI disabled and SDL package discovery explicitly
disabled builds MCP and the regression executable; its regressions pass.
Mod presentation defaults are returned values applied by the GUI.
Read-only queries now borrow a `GameView` containing const state and content.
MCP holds that view and submits all mutations through `Game`; it no longer imports
the mutable procedural runtime or access bridge. Native GUI-enabled and SDL-free
regressions and the real MCP save/item/battle probes pass this boundary.
These are intermediate results; they do not satisfy the final acceptance below.

Baseline: `17d9a5b` — `Share gameplay execution and typed observations across GUI and MCP`.

## What we are taking from kys-cpp chess

The reference is the ownership and execution model in `D:/projects/kys-cpp/kys-cpp/src/ChessGameSession.h` and `.cpp`:

- The game owns its live state, RNG, phase, and pending work.
- Both frontends read that game and use the same queries to discover legal actions and choices.
- An action enters through `beginAction`; automatic work proceeds through `advanceAutomatic`.
- `submitAndDrain` is a convenience over those operations, using the same execution path.
- Presentation consumes semantic results. It does not own progression.
- Saves capture the owned game state and RNG through one backend contract.

Chess's `ChessManagementRules`, `ChessGameQueries`, `ChessGuiSessionAdapter`, `ChessJsonProtocol`, and `ChessSessionCheckpoint` demonstrate those responsibilities in practice. We should adopt that structure while retaining this game's procedural mechanics, script format, packed records, and mod rules.

The important change is ownership. Renaming the current MCP `Session`, or wrapping its worker, would leave the present architecture in place.

## Why the committed cleanup is still incomplete

The cleanup created useful shared execution and observation code, but the live game remains global. The GUI still reads and mutates those globals. `GameState` currently copies globals into a checkpoint; it is not the live state owner. `GameFrontend` is a partial input callback interface, and `Frontend == nullptr` selects GUI behavior.

MCP's pending decisions live in its adapter. To wait for an answer, it blocks a worker inside a native menu or script call. The native call stack therefore holds part of the game's progress. Battle and script execution still interleave SDL input, drawing, animation, and mutation. `kys_core` also links SDL, fonts, and audio into the MCP executable.

The existing shared mechanics are worth keeping. The next migration must change who owns state, choices, and continuation.

## Target ownership

Use `Game` as the proposed owner name. A separate application host may manage files, windows, and process lifetime; it does not run gameplay. No additional runtime wrapper is needed around `Game`.

```mermaid
flowchart TB
    GUI["GUI: input, menus, rendering, animation, audio"]
    MCP["MCP / CLI: argument decoding and response encoding"]
    Game["Game: authoritative state, RNG, phase and continuation"]
    Queries["Shared queries: legal actions, choices, costs, targets"]
    Mechanics["Existing mechanics, script interpreter and mod rules"]
    Content["GameContent: baseline records, maps, bytecode and rule definitions"]
    Saves["Shared save / load contract and file codecs"]

    GUI -->|"query / submit / advance"| Game
    MCP -->|"query / submit / advance"| Game
    Game --> Queries
    Game --> Mechanics
    Game --> Content
    Game --> Saves
    Game -->|"const views, pending decisions and presentation events"| GUI
    Game -->|"typed observations and results"| MCP
```

| Component | Owns | Does not decide |
|---|---|---|
| `Game` | Mutable records, position, inventory, script variables, battle state, gameplay RNG, phase, pending decision and continuation | Window layout, animation timing, JSON shape |
| `GameContent` | Loaded baseline data, script bytecode, static maps and rule definitions | Current campaign mutations |
| Shared queries and mechanics | Eligibility, costs, target sets, effect calculations and progression | Frontend identity |
| GUI | Cursor, menu navigation, text paging, camera interpolation, textures, sound and animation playback | Whether an action or target is legal; when a turn ends |
| MCP / CLI | Protocol schemas, decoding, encoding, request handling and save-file naming | Game choices, battle scheduling or script continuation |
| Observation | A typed read-only projection, assembled when requested | Authoritative state or a second set of rules |

Roles, items, scenes, magic and shop records can be modified by scripts. Their current values belong to live state even when their initial values came from content. Preserve the existing record layouts. Classify mixed fields by their actual readers and writers before moving them: something drawn on screen can still be script-visible game state.

`runtime` means the code and state needed to advance the game. It does not need to become another layer between `Game` and its callers.

## Public contract

The intended API follows the chess model. Names below describe responsibilities rather than prescribe every final signature:

```cpp
class Game {
public:
    const GameState& state() const;
    GameObservation observe() const;
    LegalActions legalActions() const;
    ActionEvaluation validateAction(const GameAction& action) const;
    ActionResult beginAction(const GameAction& action);
    AdvanceResult advanceAutomatic(WorkBudget budget);
    ActionResult submitAndDrain(const GameAction& action);
};
```

Use named C++ structs, enums and variants for actions, decisions, results and presentation events. JSON belongs at the protocol boundary, with Glaze encoding and decoding those types. There is no JSON-shaped authoritative runtime.

`legalActions()` describes what is available in the current phase. Selection queries provide the valid items, party members, spells, cells, number ranges or other parameters for a particular action. We do not need to enumerate every possible multi-parameter combination. `validateAction()` and execution reuse the same rule evaluation and calculations that produced those choices.

The GUI uses those queries to construct menus and constrain targets. MCP exposes the same choices. Final submission still checks the proposed action, including replies to pending decisions, before mutation. Invalid input returns a normal typed result; it does not throw and roll back the game. File, protocol and corrupt-content errors stay at their respective boundaries. Unexpected engine failures remain visible rather than becoming ordinary rejected moves.

An accepted action may finish, produce a decision, or leave automatic work. `advanceAutomatic` performs bounded simulation work and returns results. It must not wait for SDL, sleep for an animation, or choose an answer. `submitAndDrain` uses the same path until the action finishes or the game needs input. Turn scheduling retains this game's existing round and progress modes; a work budget is not a new game clock.

The GUI may read const state and shared queries directly. It need not serialize an observation to draw the screen. Presentation events carry the values needed to display an effect after simulation has advanced; playback cannot mutate gameplay or consume gameplay RNG.

## Migration sequence

Implement this as one coherent cutover, with intermediate commits for review. Temporary bridges can keep builds working during the series, but they are not part of the finished design. Do not retain alternate controllers behind a flag.

### 1. Establish live state ownership and the backend contract

Primary areas: `kys_type.h/.cpp`, `kys_state.h`, `kys_game.h/.cpp`, `kys_rules.h/.cpp`, `rules/growth_state.*`, and mod hooks.

- Separate gameplay records and types from SDL resources and frontend settings.
- Make `Game` own the actual mutable `GameState`, gameplay RNG and rule state. Replace the checkpoint object's capture-on-construction meaning with explicit save capture.
- Separate content from mutable campaign records. Reuse packed records and existing buffers instead of inventing a new entity/data model.
- Pass game context into the procedural mechanics, rules and mutating mod hooks. Internal helpers may receive mutable references; public frontend access remains const.
- Define the typed action, decision, evaluation and advancement results needed by the next steps.

Completion: there is a real live owner, not a mirror of the globals. Public game types do not require SDL. Any temporary access bridge is identified for deletion in step 7; there is no mechanism that swaps a process-global active game to emulate ownership.

### 2. Make legal actions and choices authoritative

Primary areas: `EvaluateBattleAction`, `ReachableBattleTiles`, `ValidAimTarget`, `EvaluateItemUse`, GUI battle/item/party menus, and observation builders.

- Extend the existing shared evaluators into the single source of action availability and selection data.
- Move item filtering, actor/recipient eligibility, spell selection, target geometry and cancellation rules out of GUI and MCP code.
- Give reachability and targeting queries their own scratch data rather than saving and restoring live `BField` layers to answer a question.
- Make GUI menus, targeting, observations and MCP decisions consume those same results.
- Preserve the existing difference between keyboard movement and path movement through an explicit mode in the query and command.

Completion: the same query determines what the GUI offers, what MCP reports, and what final submission accepts. Queries do not mutate gameplay state or advance RNG. Normal menu browsing and cursor motion remain frontend concerns.

### 3. Move waiting and continuation into the game

Primary areas: `kys_script.cpp`, input-producing instructions in `kys_event.cpp`, new-game setup in `kys_main.cpp`, and the decision structs currently inside `kys_mcp.cpp`.

- Replace the interpreter's hidden native call-stack progress with an explicit script frame stack: script identity, instruction pointer, locals/context, child-return destination and any modified instruction words.
- Preserve opcode 50's ability to modify the current script buffer. Saving just a script id and program counter is insufficient.
- Make input-producing instructions yield a typed pending decision. A submitted reply resumes the instruction, including its branch result, then advances the same interpreter.
- Retain continuation only for gameplay that has already begun and must suspend, such as character creation, scripts and battle entry/return. Ordinary item/party menus collect arguments locally and submit a complete command; selecting a recipient or confirmation is not backend progression. Avoid a generic continuation framework.
- Preserve nested event calls, legacy input codes, `x50` writes, script dispatch order and event-exit cleanup. Audit drawing instructions for script-visible side effects before moving their presentation work.
- Treat dialogue content as backend output. Ordinary page advancement stays local to the GUI; input that affects script flow becomes a backend decision. Delays become presentation cues unless a game rule explicitly depends on them.

Use character creation and an opening scripted interaction as the first complete slice: name input, reroll/confirmation, dialogue, a choice and continuation. Drive it through the native API without a worker blocked in a menu.

Completion: the converted path can return to its caller, expose its pending decision, and resume from typed state. No frontend callback is needed to hold its progress alive.

### 4. Cut exploration, items and party operations over completely

Primary areas: world/scene loops in `kys_main.cpp`, the exploration commands in `kys_game.cpp`, event handlers, `MenuItem`, `UseItem`, `MenuMedcine` and `MenuMedPoison`.

- Keep step, interaction, scene-entry/exit/jump ordering and script effects in backend operations.
- Convert ordinary item and party effects to complete typed commands containing item/actor/recipient and any required consent. Shared read-only queries supply eligible choices and required confirmations. GUI menus collect those arguments locally; MCP supplies them directly. Cancellation before submission sends no gameplay command. An item that starts an event enters the existing owned script execution path.
- Move game mutations out of walking animations and menu handlers. Emit movement, transition, dialogue and effect events for presentation.
- Keep navigation/travel as convenience planners that issue ordinary backend steps and stop when a decision, event or transition requires attention.
- Leave inventory browsing, sorting for display and status screens in the GUI where they do not change gameplay.

Completion: GUI and MCP can perform an exploration interaction, use an item and change scene through the same backend operations. The GUI collects or cancels recipient selection locally; both frontends submit the same complete item/party commands. Their adapters contain no position-writing or effect-application alternatives.

### 5. Cut battle over to owned progression and presentation results

Primary areas: `Battle`, `BattleMainControl`, `SelectGuiBattleCommand`, `MoveAnimation`, attack/effect routines and `AutoBattle` in `kys_battle.cpp`.

- Put battle setup, roster decision, scheduler position, current actor, remaining movement, turn completion and settlement in backend state.
- Retain both schedulers, mod special events, custom item/magic dispatch order, experience, level-up and book progression.
- Preserve canceling partial movement as an explicit game rule with turn-start movement state. This is distinct from generic command rollback.
- Split movement and attack state changes from their animation playback. Return the path/effect information the GUI needs to animate them.
- Make AI planning use the same eligibility and targeting queries, and submit its selected actions through shared execution. Preserve deliberate AI-specific rules rather than changing game balance during the refactor.
- Advance automatic combat through the same bounded API used by both adapters. A battle started by a script returns its result to the waiting script frame.

Completion: manual GUI commands, MCP battle commands and automatic battle reach the same scheduler and effects. The backend runs and settles a battle without SDL input, graphics or timing.

### 6. Unify save/load around owned state

Primary areas: `kys_save.h/.cpp`, the current checkpoint code in `kys_state.h`, `LoadR`/`SaveR`, and frontend save controls.

- Define one versioned typed save payload from backend state, RNG, rule state and continuation. Both frontends call the same capture/load operations.
- Make save availability a backend rule shared by GUI and MCP. Player saves require an idle world or scene with no active event, battle, creation, transition or other operation; a returned input decision does not grant permission to save. Retain complete explicit continuation in the state payload for internal snapshot/restore coverage and future use, without exposing mid-event player saves. Do not serialize arbitrary C++ call stacks or partially executing instructions.
- Keep ordinary save availability consistent with existing game rules in both frontends. The backend supplies the availability result and rechecks it when capturing a player save; adapters only select storage labels/slots. The save implementation owns completeness; callers do not select which internal arrays or snapshots matter.
- Keep legacy native files as import/export codecs. Import converts into current owned state. Legacy files cannot preserve fields they never stored, such as complete gameplay RNG or a pending script; define that import behavior explicitly.
- Preserve the existing growth RNG metadata and loading semantics. Keep visual randomness separate.
- Use Glaze for new JSON serialization of typed data. Preserve native binary record codecs where format compatibility requires them; do not hand-assemble JSON or replace packed records solely to serialize them.
- Rebuild derived query/render caches on load. File labels and slot names remain frontend storage choices.

Completion: saving and loading through either frontend restores the same game continuation contract. `GameState` is no longer a second hand-maintained list of globals to capture and restore.

### 7. Finish adapters, build boundaries and deletion

Primary areas: `kys_mcp.cpp`, `kys_frontend.h/.cpp`, `kys_observation.*`, GUI loops, mod presentation hooks and `bin-c/CMakeLists.txt`.

- Reduce MCP to typed request translation, calls into `Game`, Glaze serialization and process/file handling. Preserve existing tool names and useful response fields where possible.
- Remove MCP's gameplay worker, condition-variable prompt mechanism, pending-decision ownership and JSON-based reply validation. Any remaining thread serves a real transport or presentation purpose.
- Make GUI polling drive local UI state, submit actions and play returned presentation events. Polling, rendering and audio do not run inside backend execution.
- Split an actual SDL-free game library from the GUI library. Native MCP/CLI link the game library and protocol dependencies; SDL discovery is conditional on building the GUI. Keep asset decoding needed by gameplay on the backend side.
- Reuse the same game library in the WebAssembly GUI.

Required deletion before completion:

- `GameFrontend` callbacks that synchronously obtain gameplay input, and the global `Frontend`/`Headless()` gameplay branches.
- Remaining mutable gameplay globals and temporary access aliases; GUI/MCP imports of backend mutation internals.
- Duplicate GUI/MCP legality checks and gameplay orchestration.
- The old blocking interpreter/controller paths and mutations inside animations.
- The old checkpoint capture/restore implementation and separate frontend persistence logic, while retaining explicitly required file codecs.
- Forwarding wrappers, compatibility execution modes and temporary cutover switches with no permanent responsibility.

Completion: a native MCP/CLI build can configure and run without graphical dependencies. Reviewing the real callers shows one owner for each gameplay operation. No adapter asks whether execution is headless to determine a game result.

## Focused verification

Use the existing native rules tests and extend them only where the changed boundary needs coverage. No large new test framework or exhaustive replay matrix is required.

1. Build native game, GUI and MCP/CLI; run the existing Dragon rules regressions, including both battle schedulers.
2. Use a compact scripted native scenario covering character creation, a nested script choice, movement/transition, an item/party selection with cancellation, and a battle. Include partial movement cancellation, a normal action and settlement. Add a small targeted fixture for mutable script words if the scenario does not exercise them.
3. At a few decision boundaries, confirm that querying choices leaves state/RNG unchanged, that displayed choices validate, and that an invalid submission leaves them unchanged. Confirm player save requests reject during a script choice and a battle decision, leaving previous slots intact. Use internal snapshot fixtures to verify continuation restore at those states; exercise ordinary player save/load at an idle scene/world boundary.
4. Exercise the real MCP dispatch and GUI command translation with equivalent choices at representative boundaries. Reuse scenario data rather than duplicating rule assertions for each adapter.
5. After native behavior works, build WebAssembly and use Browser Use for the UI smoke: new game or load, dialogue/choice, movement, item cancellation and a battle action. Check that presentation follows backend results and controls expose its choices.

Inspect the CMake links and adapter dependencies once at the final cutover. Do not repeatedly rebuild unrelated configurations or add architecture linting machinery for this refactor.

The committed baseline already passed its native tests and a WebAssembly browser smoke. Those establish the starting point; they do not prove the proposed separation is implemented.

## Replay after the separation

Owned state, explicit actions, explicit continuation and captured RNG provide the foundation for the chess replay machinery. A subsequent step can record a starting save/content identity and the accepted typed actions, then replay them through the same submission/advancement API. Script answers and character rerolls are actions too; UI cursor motion and animation ticks are not.

Full journal formats, state hashes, verification modes, export UI and tournament tooling can follow as a separate deliverable. They are useful capabilities of the reference architecture, but the initial migration does not depend on implementing all of them. Automatic full-state transactions or per-action snapshots are not needed for normal legal-action handling.

## Acceptance

The migration is complete when the GUI and MCP consume one owned game, its legal choices, its pending work, and its save/load contract; the backend runs without SDL; and the superseded paths are deleted. Existing mechanics and presentation remain recognizable. Shared code replaces duplicated knowledge rather than adding another layer around it.
