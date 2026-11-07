# System ownership and methods refactor

Status: implementation complete, 2026-11-08. Checkpoints and the audited
field assignments are recorded below.

Baseline: `c16bf89` (`Modernize content I/O and menu interfaces`).

## Objective

Make the major systems responsible for their data, lifecycle and operations.
Replace broad mutable runtime access with methods on cohesive objects. Preserve
current gameplay, presentation, script compatibility and persistence behavior.

The previous migration established campaign lifetime ownership, read-only
frontend access and scoped resources. This follow-up establishes mutation
authority inside that boundary. An extraction is complete when its callers
cannot bypass the owning object's operations to edit its internal state.

## Target structure

```mermaid
flowchart TD
    Host["Application lifetime"] --> Game["Game: commands, execution order, snapshots"]
    Host --> Gui["GuiSession"]
    Game --> Content["GameContent: immutable loaded content"]
    Game --> Campaign["Campaign: records, party, inventory, assignments"]
    Game --> Exploration["Exploration: positions, scene entry, transitions"]
    Game --> Scripts["ScriptMachine: memory, frames, pending script input"]
    Game --> Battle["BattleSystem: field, actors, scheduling, attacks, settlement"]
    Gui --> Audio["AudioPlayer"]
    Gui --> Render["Renderer and asset caches"]
    Gui --> Input["Menus, input and navigation"]
    Gui -. "commands and read-only queries" .-> Game
```

These are composition and responsibility boundaries. Use ordinary members where
practical, with heap storage for large data or implementation hiding. Resolve
mod and combat policies through the existing interfaces.

| Owner | Authoritative data and responsibility |
| --- | --- |
| `Game` | Command dispatch, active game mode, character creation, invocation event/item context, scheduling priority, gameplay RNG, presentation output, save provenance and capture/restore coordination. |
| `Campaign` | Mutable role/item/scene/magic/shop records and counts, inventory, party, equipment/book links, campaign rule settings and persisted rule metadata. |
| `Exploration` | World/scene positions and facing, ship state, current scene, jump guards, scene entry continuation, script-visible scene/camera fields, and derived entrance lookup. |
| `ScriptMachine` | Word memory, frame stack, modified frame words, script decisions and counters, tournament continuation and explicit script return bookkeeping. |
| `BattleSystem` | Battle field/record, participants/order, targeting state, result/round, operation/control/attack continuations, battle decision counter and derived presentation-map cache. |
| `AudioPlayer` | Audio initialization, mixer/tracks/clips, track allocation, current/pending playback and applied volume. |
| GUI components | Input repeat state, local menu selections, navigation, animation playback and rendering resources. |

Audit every existing `GameState`, `GameRuntime` and `GuiContext` field against
this table before moving it. Mixed script-visible fields require examination
of their readers and writers; record the final field assignment in this
document. Preserve all existing values, including inactive battle data.

Systems receive only the collaborators they actually use. Store stable borrowed
references to owners or immutable content once. Methods accept the changing
inputs. Gameplay systems must not retain `Game&` or `GameRuntime&` as a shortcut
to other systems. `Game` mediates script/battle/exploration control transfers;
ordinary domain operations use `Campaign` directly.

## Compatibility requirements

- Preserve packed records, field offsets, word widths, Big5 bytes, reserved
  growth metadata and native save import/export behavior.
- Retain save schema 7, existing JSON keys, MCP fields, decision IDs and player
  save availability. Internal snapshots still support pending operations.
- Preserve integer arithmetic, RNG algorithms and draw order, inventory order,
  actor ordering, both battle schedulers and cancellation semantics.
- Preserve presentation payloads/order, GUI input timing and Web audio behavior.
- Preserve instruction boundaries, advancement priority and work-budget accounting.
- Keep the backend free of SDL and retain independent concurrent game instances.

Live objects own one copy of each field. Keep the existing flat save shape as a
serialization contract: snapshot capture assembles it at an explicit boundary;
restore decodes and validates before updating live owners. Read-only views
borrow live data and must not build a full snapshot for rendering or queries.
Maintain explicit metadata/adapters for the current serialized representation.

Existing raw script writes need a privileged compatibility adapter with the same
write semantics and growth protections. Give it named, bounded access to the
affected owners. Ordinary gameplay uses domain methods. Do not introduce new
clamping or repair historical inconsistencies as part of this refactor.

## Phase 0: establish the reference and mutation map

1. Complete the field ownership map, including event/item context, camera/scene
   animation words, clock access, RNG and derived caches.
2. Map current cross-system mutations and control transfers. In particular,
   trace script -> battle -> attack script -> return, scene-entry scripts,
   item scripts and creation/opening scripts.
3. Build GUI-enabled and SDL-free native configurations and run their existing
   regressions sequentially. Retain a runnable baseline outside build outputs
   that the refactor will overwrite.
4. Reuse existing deterministic fixtures for selected before/after comparisons:
   item/equipment changes, nested mutable scripts, scene transitions, both
   schedulers, movement cancellation, settlement and pending-state restoration.
   Capture representative pre-refactor v7 saves and MCP responses.

Compare records and serialized values, RNG state, decisions, continuations,
presentation events and work counts at the same boundaries. Pointer addresses
and GUI wall-clock timestamps are not comparison targets. Add small fixtures
only where the existing coverage cannot demonstrate a required contract.

Completion: the starting behavior is reproducible and every live field has one
assigned owner. This phase does not require a general replay or tracing framework.

## Phase 1: complete AudioPlayer ownership

Primary files: `kys_audio.*`, `kys_gui_resources.*`, `kys_web.*`, GUI startup,
settings and presentation playback call sites.

1. Turn `AudioSystem` into `AudioPlayer` with private resource and playback state.
   Move current/pending track state and applied volume out of `GuiResources`.
2. Move initialization, loading, track allocation, playback, stop, reset and
   volume behavior into methods. Supply resource resolution explicitly.
3. Route native and Web playback through the same owner. Make Web callbacks
   refer to the appropriate audio session without restoring broad GUI access.
4. Remove the audio free-function API and direct external track/cache mutation.

Representative API: `playMusic`, `stopMusic`, `playSound`, `setVolume`, `reset`.

Completion: the audio implementation has no `GuiContext` or gameplay-runtime
dependency; callers can request playback but cannot manipulate its tracks.
Verify startup/cleanup, missing assets, music replacement, volume, Web pending
playback and session isolation. Preserve the existing load/fallback policies.

## Phase 2: establish Campaign as the gameplay mutation boundary

Primary files: `kys_operations.*`, `kys_party.cpp`, `kys_effects.*`, record/rules
access, relevant mod hooks, observations, native loading and save payload code.

1. Move campaign records, inventory, roster and campaign settings behind
   `Campaign`. Keep packed record storage and record identities intact.
2. Make inventory quantity changes, equipment/book assignment, party changes,
   learning and item effects methods. Move validation and coordinated updates
   into the appropriate operation, preserving confirmation requirements.
3. Expose const record views and narrow mutation operations for role mechanics.
   Existing combat/progression policy calculations can remain free functions or
   policy methods; their mutable inputs must be restricted to their actual scope.
4. Change script handlers and mod hooks to call these operations. Isolate raw
   legacy record writes in the explicit compatibility adapter.
5. Introduce the snapshot mapping for moved fields and migrate affected queries
   to live read-only views. Remove the moved fields from authoritative runtime
   storage rather than keeping a synchronized mirror.

Representative API: `itemQuantity`, `changeItemQuantity`, `equip`,
`assignPracticeBook`, `learnMagic`, `removePartyMember`, `applyItem`.

Completion: inventory and assignment invariants have one mutation entry point.
Item removal still applies the existing equipment-link cleanup policy; existing
save inconsistencies and practice-book exceptions remain unchanged. Verify
replacement/refusal, saturation, compaction/order, consumption and mod behavior.

## Phase 3: make Game coordinate ScriptMachine and Exploration

Primary files: `kys_backend.*`, `kys_character.*`, `kys_script.*`, `kys_event.*`,
`kys_exploration.cpp`, `kys_script_memory.h`, continuations and save/view adapters.

1. Move `advanceGameOperation` into `Game` and preserve its current scheduling
   priority and work accounting exactly before changing subsystem organization.
2. Give `ScriptMachine` private ownership of memory, frames and pending script
   input. Move invoke, validate/answer, advance and return operations into methods.
3. Replace caller edits of `frames.back()` with a complete invocation request
   carrying return context. Keep modified frame words and all progress explicit
   in serializable state.
4. Give `Exploration` its assigned state, entry continuation and entrance cache.
   Move step, face, interact, enter/leave, transition and navigation operations
   behind its methods, preserving keyboard/path distinctions and stop conditions.
5. Return typed control outcomes to `Game` for battle requests, script requests,
   completion and waiting. Apply the corresponding handoff at the same existing
   instruction boundary; handoffs do not add artificial work units.
6. Move mode changes and invocation context through `Game`'s coordination path.
   Extract creation methods into `Game` where they orchestrate these owners.
7. Extend snapshot/view adapters for the moved state and remove obsolete storage
   and mutable-runtime entry points as each subsystem is cut over.

Completion: scripts cannot inspect battle continuation internals or alter
exploration fields through a shared state object. Exploration cannot modify
script frames. Verify nested returns, tournament scripts, choices and stale
answers, event/item context, creation, scene jumps and instruction-50 mutation.

## Phase 4: make BattleSystem own the complete battle lifecycle

Primary files: `kys_battle.*`, `kys_battle_control.*`, combat rule implementations,
`kys_game.cpp`, battle observations/presentation and snapshot adapters.

1. Move battle storage and all three continuations into a private `BattleSystem`.
   Retain its inactive data for script and save compatibility.
2. Move begin, roster validation/submission, command evaluation/submission,
   movement, attack advancement, scheduling and settlement into methods.
3. Use `Campaign` for persistent role/inventory effects. Expose borrowed const
   battle views for targeting, GUI rendering and MCP observations.
4. Return attack-script requests and battle completion to `Game`. Replace
   sibling frame/stage edits with explicit resume operations that retain the
   current script-depth and return semantics.
5. Keep AI search and geometry as private helpers or calculations with narrow
   inputs. Keep the current rule policies and formulas.
6. Move battle map capture/cache behavior into the battle boundary. Remove old
   free-function and runtime-access paths once callers use the owner.

Representative API: `begin`, `rosterChoices`, `answerRoster`, `evaluate`,
`submit`, `advance`, `interruptAuto`, `view`.

Completion: `BattleSystem` controls field/actor consistency, order changes and
turn/attack/settlement progression. Verify both schedulers, movement cancellation,
auto interruption, scripted attacks, win/loss settlement and restore at each
existing pending boundary. Check work counts and event order against the baseline.

## Phase 5: give GUI components stable, narrow dependencies

Primary files: `kys_gui_context.*`, GUI menu/exploration/path/status components,
`kys_frontend.*`, `kys_draw.*`, `kys_presenter.*`, assets and startup.

1. Make `GuiSession` compose the audio owner, rendering/assets, menu and
   exploration-input components. It borrows `Game`.
2. Bind menu/input/render collaborators once and move their cohesive operations
   into methods. Remove repeated `GuiContext&` parameters from those components.
3. Give `Presenter` and asset caches explicit rendering dependencies rather than
   a reference to the entire GUI resource container. Keep destruction and cache
   invalidation dependencies visible in construction/member order.
4. Keep ordinary selections, cancellation, path scratch and animation local.
   Rendering reads borrowed views/captured events; gameplay mutations use `Game`.
5. Remove direct access to mutable sibling resource containers and delete
   obsolete procedural forwarding APIs.

Completion: audio, menus and rendering can be understood from their constructors
and method interfaces. Verify dialogue repeat, touch/keyboard behavior, menu and
recipient cancellation, load/quit cleanup and representative native/Web rendering.

## Phase 6: close the migration and verify compatibility

1. Remove the mutable catch-all `GameRuntime` API. A private composition object
   may remain behind `Game` for implementation hiding, with no gameplay helper
   receiving it or retrieving unrestricted mutable state.
2. Complete borrowed read-only `GameView` projections and migrate consumers of
   the old live `state()` interface. Snapshot creation remains explicit.
3. Validate a decoded snapshot before committing owner updates. Preserve owner
   identity across restore; rebuild derived caches and clear/recreate pending
   presentation output exactly as today. Do not retain element references or
   spans across restore/container replacement.
4. Update test fixture access to the new owners without adding production state
   mutation backdoors. Remove temporary migration adapters after all callers move.
5. Update `cpp-ownership-and-style.md` to document the final graph and method
   conventions, including the retained compatibility access path.
6. Build native GUI/MCP and SDL-free configurations; run their suites sequentially.
   Run real MCP scenarios and browser backup tests. Build WebAssembly and perform
   a browser smoke of load/new game, dialogue, movement, menus, cancellation,
   battle and idle save/load. Verify pre-refactor saves and native imports.

Completion requires both behavioral equivalence and the ownership boundaries.
Search for surviving mutable `GameRuntime` parameters, broad owner back-references,
public mutable subsystem storage and callers that bypass domain methods. Review
each remaining occurrence. Changes of class names or function spelling alone
do not satisfy completion.

## Delivery and scope

Implement phases in order as reviewable commits, keeping the native build and
affected regressions working at each checkpoint. Within a phase, cut over one
owner at a time and delete its replaced path. A temporary adapter is explicitly
tracked and removed before the final migration is considered complete.

This work introduces no gameplay changes, deployment, entity inheritance tree,
generic service registry or event-bus framework. Keep policy calculations and
small algorithms as free functions when they have no natural owning context.
Use methods for domain operations, state transitions, stable collaboration and
resource lifecycles.

## Implementation audit

The field names below are C++ names; schema 7 retains the existing JSON names.
Every member of the baseline `GameState` and `GameRuntime` is assigned here.

| Owner | Baseline fields |
| --- | --- |
| Game | `location`, `currentEvent`, `currentItem`, `characterCreation`, `campaignStarted`, `gameRandomState`; runtime `conversion`, `presentationEvents`, `legacySaveLineage`, `clockOrigin`, and immutable `contentStorage_`/`content` |
| Campaign | `teamList`, `inventory`, `roles`, `items`, `scenes`, `magics`, `shops`, `sceneAmount`, `roleCount`, `itemCount`, `magicCount`, `sceneTiles`, `sceneEvents`, `semiRealTime`, `maxAddPro`, `expRate`, `ruleRuntime`, `ruleConfig` |
| Exploration | `inShip`, `savedSceneIndex`, `worldX`, `worldY`, `sceneX`, `sceneY`, `worldFacing`, `shipX`, `shipY`, `shipX1`, `shipY1`, `shipFace`, `exitSceneMusicNum`, `sceneRolePic`, `needRefreshScene`, `cameraX`, `cameraY`, `sceneFacing`, `sceneStep`, `currentScene`, `sceneJumpGuardX`, `sceneJumpGuardY`, `sceneEntry`; derived `entrance` |
| ScriptMachine | `x50`, `scriptContinuation` (frames, mutable frame words, tournament continuation, return-event/scene-transition bookkeeping, pending decision and next decision counter) |
| BattleSystem | `battleField`, `battleRecord`, `currentBattle`, `battleRoles`, `battleRoleCount`, `battleCursorX`, `battleCursorY`, `battleAimX`, `battleAimY`, `battleResult`, `battleRound`, `battleControl`, `battleOperation`, `battleAttack`, `nextBattleDecision`; derived `battlePresentationMap` |

`sceneTiles` and `sceneEvents` are mutable campaign records, including legacy
instruction-50 writes. Camera, facing, refresh and actor-picture words remain
Exploration data even when scripts set them. `currentBattle` and `battleResult`
remain retained outside active battles. The script clock measures elapsed time
from the Game's steady-clock origin; it is neither saved nor a GUI clock.
`semiRealTime` is a persisted campaign rule, consumed by the battle scheduler.

The baseline GUI assignment is:

- AudioPlayer: all `AudioSystem` members, `nowMusic`, `pendingTrack`,
  `pendingTimes`, `pendingFromBeginning`, audio subsystem initialization and
  applied music/effect gain. `volume`/`soundVolume` are GUI preferences supplied
  to the player; `startMusic` and `previousBattleMusic` are presentation choices.
- Rendering/assets: presenter, all surface/font/texture/window/renderer handles,
  palette arrays, sprite bytes/indices/counts, portrait borrows, occlusion data,
  extended ground, image dimensions, clouds, title geometry, displayed battle
  map, fonts, the scene-image mutex and rendering/display preferences.
- Input/menus: event/watch state, navigation scratch, dialogue repeat,
  joystick/touch/virtual-key state, free-walking/battle-selection flags, quit
  state, destination event, inventory sorting and local menu selections.
- Session presentation/settings: remaining title/version, speed/animation,
  music preference, save-slot, clock/timer and animation bookkeeping. GUI
  `nowTime`/`beginTime` are presentation clocks, distinct from Game's clock.

Control transfers at the baseline:

1. Game advances script, attack, battle operation, battle control, scene entry,
   then character creation, in that exact priority. A successful advancement
   consumes one unit; a handoff itself consumes no extra unit.
2. Opcode 6 advances its PC before beginning a battle and records depth plus
   win/loss offsets. Battle settlement applies the branch to that waiting frame.
   A tournament similarly waits at its explicit Result stage.
3. Attacks save script depth before invoking an attack/item script. The script
   runs above the waiting battle; returning to the recorded depth resumes the
   attack. Ordinary nested scripts retain their own modified word vectors.
4. Exploration events save return-event and transition context in the invoked
   frame. Scene-entry progress waits for frames to finish before its standing
   event and completion. Item scripts retain the invoking item context.
5. Creation owns name/stat decisions, enters the initial scene, and waits for
   entry/opening scripts before marking the campaign started.

Phase 0 reference: native GUI and SDL-free CTest suites are run sequentially.
Runnable baseline executables and dependency DLLs are retained locally in
`tmp/system-ownership-baseline`, outside rebuilt outputs. The reproducible
`tools/system_ownership_compare.py` probe captures MCP responses, item effects,
creation/opening decisions, battle roster/turn/movement/cancel/rest and save
availability, and compares full decoded v7 snapshots. Reference saves and
transcripts are retained locally in `tmp/system-ownership-comparison/baseline`.
Existing synthetic regressions cover nested mutable scripts, both schedulers,
scripted attacks, transitions, settlement and pending-state restoration.

Checkpoint 0 (`c6756f9`): both native configurations built; GUI and SDL-free
regressions passed sequentially. The retained MCP executable produced the
reference transcripts and schema-7 saves.

Checkpoint 1: `AudioPlayer` privately owns audio initialization, mixer, tracks,
clips, current/deferred playback and applied gain. Resource paths and cache
sizes are supplied explicitly. Web polling calls the same session owner.
The old audio free functions and external track/cache access are removed.
Public-lifecycle regression coverage uses a dummy audio device and a tiny WAV
fixture to check replacement refusal for missing assets, independent sessions,
repeatable reset and teardown. The native GUI suite passed and all 25 MCP
responses plus three full v7 snapshots matched the reference. Browser backup
tests passed.


Checkpoint 2: `Campaign` owns the packed campaign records, inventory, roster,
settings and persisted rule metadata. Inventory, equipment/book assignment,
party transfer, learning and item effects now use owner methods. Borrowed const
views point at that storage; capture/restore explicitly maps it to the unchanged
flat schema-7 snapshot. Native import decodes before restoring the same owners.
Legacy opcode writes use the named `LegacyCampaignAccess` adapter and retain
the existing growth guards. Test-only fixture access supplies synthetic records.

Both native configurations built and their regressions passed sequentially.
The reference comparison matched all 25 MCP responses and three complete v7
snapshots. WebAssembly built successfully and the browser rendered the title
screen. The final browser gameplay smoke remains part of checkpoint 6.

Tracked temporary paths: `GameLiveState` owns the remaining systems' fields;
combat/progression policy methods still receive `GameRuntime&`. These paths
must be removed in phases 3–6. The read-only live projection and explicit
snapshot field list are the migration adapters, not duplicate live storage.


Checkpoint 3a: Game owns the advancement loop and creation orchestration.
The priority remains script, attack, battle operation, battle control, entry,
creation. `ScriptMachine` owns word memory, mutable frames, tournament progress,
decisions and counters. Complete `ScriptInvocation` requests replace external
frame edits; returning a frame or requesting battle produces a typed outcome
that Game applies at the same instruction boundary.

`Exploration` owns positions, camera/animation words, scene-entry progress and
the derived entrance map. Its operations receive a borrowed read-only view and
return typed mode/event/script/item handoffs for Game. Navigation and step-mode
semantics remain in the owner. Ordinary script and item callers use named
position, camera, picture and refresh methods. Creation now enters scenes
through Game. Snapshot mapping covers both extracted owners.

The GUI and SDL-free regressions passed sequentially; all 25 MCP responses and
three full v7 snapshots match the baseline. Remaining phase-3 migration work:
script instruction handlers still receive the temporary runtime collaborator,
and battle return/actor notifications still call ScriptMachine directly.
Those dependencies will be narrowed with the battle boundary before closure.


Checkpoint 4: `BattleSystem` privately owns the field, retained record and actors,
ordering, targeting, all three continuations, decision counter and map cache.
Its methods own initialization, roster/command submission, movement, attacks,
scheduling and settlement. Combat policies receive restricted execution inputs
and explicit role/actor access; scalar policies receive only read-only data and
the gameplay random stream. `GameplayRandom` owns that stream with unchanged LCG
arithmetic. Battle returns typed item, actor, invocation, mode and script-return
handoffs for Game to apply; it never edits ScriptMachine or Game state.

Both native suites passed sequentially. All 25 full MCP responses and three full
v7 snapshots match the retained baseline. The comparison caught an operand
evaluation-order change in battle tie-breaking; the two draws now explicitly
retain baseline left-to-right order. Script handler dependencies, remaining
Runtime helper APIs and GUI composition are still tracked migration work.


Checkpoint 3b/6a: Script handlers now receive `ScriptExecution`, which exposes a
read-only projection and domain operations. Mode changes and nested invocations
are typed handoffs applied by Game. ScriptMachine loads invocation words from its
retained content; Game coordinates exploration preparation. Item scripts, party
dismissal, debug commands, native loading and snapshot restoration are Game
methods. Settings and mod setup receive restricted Campaign execution inputs.

The mutable `GameRuntime` helper API and `GameLiveState` are removed. Game's
private `Impl` composes the owners and only Game's own control data; the flat
live projection contains borrowed const references directly into owners.
Snapshots explicitly map all fields, validate before restore, preserve owner
identity, rebuild caches and recreate presentation output. Test-only fixtures
retain their private friendships and have no production accessor.

Both native suites passed sequentially and all 25 MCP responses plus three v7
snapshots match. GUI ownership and final Web/browser verification remain open.


Checkpoint 5a: drawing, text, tile/portrait/effect/font loading, screen updates
and rendering geometry are `GuiRenderer` methods with a retained read-only
GameView and presentation clock. Presenter now binds only its target surface
and texture handles, with explicit rebinding when surfaces are replaced. It has
no GUI resource-container reference. The native GUI regression suite passed.

The `migrationResources` borrow is a tracked temporary GUI cutover path. Input,
menu and startup callers still use it until their state and operations move;
this checkpoint does not complete phase 5.

Checkpoint 5b: `GuiSession` privately composes preferences, AudioPlayer,
GuiRenderer, GuiInput, GuiMenus and GuiExplorationInput. Menus, settings,
startup, presentation and walking now use retained collaborators and owner
methods. Specific callbacks coordinate session presentation/control transfers;
components never retrieve a mutable session or sibling resource container.
Input event/repeat/watch state and menu sorting/quit state are private.
Navigation scratch belongs to exploration input. The scene-image mutex belongs
to rendering because only scene image generation locks it.

The `migrationResources` path and procedural GUI forwarding headers are removed.
The test-only runtime alias is explicitly named `FixtureRuntime`. Lifecycle
coverage also checks repeated event-watch registration, event/session isolation
and continued input after another session is destroyed. Both native builds and
regression suites passed sequentially. All 25 MCP responses and three full v7
snapshots still match the retained baseline. Browser backup tests passed.
WebAssembly builds and packages successfully; the final interactive browser
smoke is in progress.

Checkpoint 6: all temporary ownership adapters are removed. Production code has
no mutable `GameRuntime`, `GameLiveState`, `GuiContext`, `migrationResources` or
`AudioSystem` path. Game keeps the owner composition private; domain operations
and typed control transfers provide the mutation boundaries. Test-only fixture
friendships remain separate from production interfaces. The manual Visual
Studio project and filters include the final owner/source inventory.

Final verification passed:

- Native GUI/MCP and SDL-free builds, with both regression suites run sequentially.
- All 25 complete MCP responses and three full schema-7 snapshots match the
  retained pre-refactor executable, including RNG and continuation data.
- Browser backup tests and the WebAssembly build/package.
- Browser new game, name/stats confirmation, opening dialogue/repeat, post-intro
  load, movement, inventory rendering, menu cancellation and idle save/load.
- Browser pre-battle load and roster selection, manual movement, movement-target
  cancellation and rest through the next round.
- Retained pre-refactor v7 saves load in both browser and native MCP as idle,
  saveable games. Existing native import coverage also passes.

Reusable local checkpoints now live in `work/gui-smoke-checkpoints/`: slot 9
after the intro and slot 10 immediately before battle, plus an exported browser
backup, checksummed manifest and screenshots. Both slots were saved through the
in-game menu. The local `kys-dragon-web` test skill defaults to restoring these
checkpoints; full intro runs are reserved for creation/opening tests. Slot 10
uses boosted debug stats for control smoke tests. These ignored local fixtures
are not packaged game data or shared repository requirements.

The existing Emscripten main-loop timing and FluidSynth note-off warnings were
observed during browser smoke; neither blocked gameplay. No deployment was made.
