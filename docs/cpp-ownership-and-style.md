# C++ ownership and naming

The [system ownership and methods refactor](system-ownership-plan.md) records
field assignments, compatibility requirements, checkpoints and verification.
This document describes the resulting ownership graph and method conventions.

The C++ implementation lives in `namespace kysppc`, including its `mods` and
`rules` namespaces. System and third-party headers stay outside that namespace.
Executable entry points remain global; the browser's `web_resize`, `web_back`
and `web_clear_keys` retain C linkage and their existing exported names.
Glaze specializations stay outside the project namespace and qualify their
project types.

## Ownership

`Game` coordinates commands, advancement priority, mode changes, creation,
invocation context and presentation output. Its private `Impl` composes immutable
`GameContent`, `Campaign`, `ScriptMachine`, `Exploration`, `BattleSystem` and
`GameplayRandom`. Each live field has one owner. Gameplay systems retain their
actual domain collaborators and never retain `Game` or retrieve its private
composition object.

- `Campaign` owns packed campaign records, inventory, party, equipment and book
  links, campaign settings and persisted rule metadata. Its methods coordinate
  quantity changes, assignments, consumption, learning and role effects.
- `Exploration` owns world and scene positions, facing, ship state, camera and
  animation words, scene entry progress and the derived entrance lookup.
- `ScriptMachine` owns word memory, mutable frame words, the frame stack,
  decisions and counters, tournament progress and explicit return context.
- `BattleSystem` owns the retained battle field, record and actors, targeting,
  order, all three continuations, decisions and the presentation map cache.
- `GameplayRandom` owns the gameplay random stream. Policy calculations receive
  read-only inputs or restricted role/actor access and the stream they need.

Operations that cross script, battle and exploration control boundaries return
typed transfers to `Game`. Game applies them at the existing instruction
boundary. An invocation request supplies its complete return context; callers
cannot edit sibling frames or continuation stages. The advancement priority is
script, attack, battle operation, battle control, scene entry, then creation.
A handoff does not add a work unit.

`GameView` and `GameStateView` borrow const references directly into live owners.
Rendering and queries do not capture full snapshots. The flat `GameState` is a
serialization and internal snapshot contract, with explicit mapping in
`kys_snapshot_fields.h` and `kys_state_fields.inc`. Restore validates the decoded
snapshot before updating the existing owners, then rebuilds derived caches and
recreates pending presentation output. Never retain element references or spans
across a restore or container replacement.

Legacy script writes use `ScriptMemoryView`, `LegacyCampaignAccess` and
`LegacyBattleAccess`. These are privileged packed-word compatibility adapters;
ordinary gameplay uses owner methods. They retain byte offsets, Big5 strings,
word widths, historical write semantics and growth metadata protections.
Production code has no mutable runtime accessor. Test fixtures have private
friendship for synthetic records and pending states without a production
mutation backdoor.

## Frontend lifetime and methods

`GuiSession` borrows `Game` and privately composes preferences, audio, a
presentation clock, rendering, input, menus and exploration input. The frontend
submits gameplay commands through `Game` and reads borrowed views. Its component
constructors bind their stable collaborators once. Session callbacks expose
specific presentation/control transfers; components do not retain the session
or access mutable sibling resource containers.

`AudioPlayer` exclusively owns audio initialization, clips, mixer and tracks,
current/deferred playback and applied gain. It receives resource paths and
volume preferences explicitly. Native and Web playback use the same owner.

`GuiRenderer` privately owns window, renderer, fonts, surfaces, asset caches,
palettes, geometry and map images. `Presenter` borrows only explicit screen and
texture targets and owns its recorded frames, scaled fonts, glyphs and textures.
Targets are rebound when surfaces are replaced. Declaration order keeps the
presenter and SDL subsystems alive until their dependent resources are released.
Battle portraits borrow the persistent portrait cache, which also owns generated
fallbacks. Temporary menu backgrounds use `SurfacePtr` with the renderer's
surface deleter.

`GuiInput` owns its event watch, event storage, touch/joystick state, dialogue
repeat timing and battle input flags. It exposes a const event view and methods
for polling, waiting, translating and clearing input. It is noncopyable and
removes its event watch on destruction. `GuiMenus` owns sorting, selections and
quit-dialog state; `GuiExplorationInput` owns path scratch and walking behavior.
Menu and recipient cancellation stay local. Loading invalidates path and ambient
animation caches without changing gameplay state.

Use methods for domain operations, state transitions, stable collaboration and
resource lifecycle. Keep scalar policies, geometry and small algorithms as free
functions when they have no natural owner. Pending gameplay progress stays
explicit and serializable; executors must not hide it in a native call stack.
An outstanding script or battle decision does not permit a player save.

## Names

- Types and enum values use `UpperCamelCase`: `GameState`, `BattleAction::Wait`.
- Functions, parameters, local variables and ordinary members use
  `lowerCamelCase`: `beginAction`, `sceneX`, `currentScene`, `gameRandomState`.
- Private owning implementation members may have a trailing underscore:
  `runtime_`, `impl_`.
- Namespace names are lowercase: `kysppc`, `mods`, `rules`.
- Compile definitions and preprocessor macros retain uppercase names.

Compatibility vocabulary is deliberate. Packed native records retain their
legacy type and member names (`TRole::Data`, `TRole::CurrentHP` and others),
word positions, sizes and binary representation. Script handlers retain
`instruct_50` and the other numeric opcode names. Public MCP structures retain
their existing reflected JSON field names, including snake_case fields.
Third-party and platform APIs retain their own spelling.

Save schema 7 keeps the original JSON keys through explicit Glaze metadata:
for example, the C++ `worldX`, `roles`, `sceneTiles` and `gameRandomState` members
still serialize as `Mx`, `Rrole`, `SData` and `GameRandomState`. Renaming C++
members is not a reason to change a wire format or bump the save version.

## Verification

Build both the SDL frontend configuration and the backend-only configuration,
then run their rules tests sequentially. Tests initialize only input events and
offscreen surfaces; resource ownership coverage checks independent sessions,
repeatable cleanup and allocations released during exception unwinding. MCP and
tests retain process-local stderr failure reporting without Windows dialogs.
The interactive game retains its normal process behavior. Web builds use the
same game library and include a browser smoke of loading, menus and gameplay.

Verification for this migration is recorded at checkpoints 5 and 6 in the
[implementation plan](system-ownership-plan.md). The retained native reference
and `tools/system_ownership_compare.py` compare complete MCP responses and
schema-7 snapshots, including random state and pending operation data.
