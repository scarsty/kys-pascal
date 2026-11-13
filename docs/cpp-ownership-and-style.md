# C++ ownership and naming

This document describes the current ownership graph, method conventions and
focused verification checks.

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
Rendering and queries do not capture full snapshots. These views borrow fields
from ordinary owner data types; there is no flat serializable state mirror or
field-list macro. Never retain element references or spans across a load or
container replacement.

Player persistence is the original packed `r/s/d` trio. The codec validates all
members and growth metadata in isolated campaign data before restoring owners.
Loading resets scripts, battle, control and exploration scratch, rebuilds
entrances and presentation caches, and initializes a fresh runtime RNG. Only
idle world/scene states can be saved. Pending operations remain explicit in
memory; they have no file serialization contract.

Script word writes use `ScriptMemoryView`, `ScriptCampaignAccess` and
`ScriptBattleAccess`. These privileged adapters retain byte offsets, Big5
strings, word widths, historical write semantics and growth metadata protections.
Ordinary operations live on the owners; stable collaborators are bound once,
and methods receive changing action inputs. Scalar policies retain narrow free
functions or read-only rule inputs plus the required random stream.
Production code has no mutable runtime accessor or test access to private state.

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

Scene entry initializes the active exit track from the scene record. Opcode 8
overrides it for that visit; leaving emits the active track. Loading a scene
initializes the track from the restored record, since overrides are runtime state.

`GuiSession` owns the visible display stack, script overlays and animation clock.
Scoped menu, dialogue and input models register painters for their current values;
closing a scope removes its layer. Animation playback registers its captured scene
and current frame as a scoped background. Repainting composes that background,
script graphics and visible layers in order, without saving or restoring pixels.

One session-lived Asio executor drives UI coroutines on the SDL thread. SDL app
callbacks own the native and browser loops, queue events and advance the root
title/game flow; child menus, exploration, text/number entry and battle selection
suspend with `co_await`. Nested root flows are rejected. The
session frame driver advances decorative clocks independently of gameplay and
owns screen presentation. Layer lifetime changes invalidate the frame; existing
UI models use `requestFrame()` after changing their values. These requests are
coalesced, and presentation delays await a frame before progressing.

`GuiRenderer` privately owns window, renderer, fonts, surfaces, asset caches,
palettes, geometry, the active terrain/depth cache and `Presenter`. RLE groups
decode once into INDEX8 surfaces sharing its palette, with separate coverage so
all 256 indices remain usable. Embedded PNG records keep ARGB color and alpha.
Fighter groups belong to the current battle. Battle portraits borrow the persistent
portrait cache, which also owns generated fallbacks. SDL handles use exclusive RAII
ownership and surfaces are destroyed directly.

Native and Web use the same `Presenter`: build one ordered frame command queue,
execute it once, upload one output texture, present once, then discard the commands.
Commands borrow assets for that frame and capture palette, clipping and blending
values. Software composition runs at the actual output resolution; cached glyphs
are rasterized at the output font size. There is no retained frame history or
screen snapshot. The GPU texture is derived from the composed frame on demand.
Asset replacement clears pending commands first. Declaration order keeps SDL
subsystems alive until all dependent resources are released.

Live scene capture returns a value; animation events retain their own exclusive
snapshot. The battle building surface is allocated on the first battle-map render
and reused by later battles.

Static battle terrain remains in `GameContent`; presentation events carry its map
ID. A modified map or scene animation uses an exclusive, movable snapshot. The
renderer rebuilds terrain on map switches, scene edits, palette changes and save
restoration. Ordinary frame composition does not announce resource loading.

`GuiInput` owns its event watch, event storage, touch/joystick state, dialogue
repeat timing and battle input flags. It exposes a const event view and methods
for polling, waiting, translating and clearing input. It is noncopyable and
removes its event watch on destruction. `GuiMenus` owns sorting, selections and
quit-dialog state; `GuiExplorationInput` owns path scratch and walking behavior.
Menu and recipient cancellation stay local. Loading invalidates path and ambient
animation caches without changing gameplay state.

Awaitable UI operations use standalone Asio and keep transient presentation
models in coroutine frames. The SDL callback boundary and a buildable example are described in
[SDL UI coroutines](cpp-ui-coroutines.md).

Use methods for domain operations, state transitions, stable collaboration and
resource lifecycle. Keep scalar policies, geometry and small algorithms as free
functions when they have no natural owner. Pending gameplay progress stays
explicit in memory; executors must not hide it in a native call stack.
An outstanding script or battle decision does not permit a player save.

## Names

- Types and enum values use `UpperCamelCase`: `CampaignData`, `BattleAction::Wait`.
- Functions, parameters, local variables and ordinary members use
  `lowerCamelCase`: `beginAction`, `sceneX`, `currentScene`, `gameRandomState`.
- Private owning implementation members may have a trailing underscore:
  `runtime_`, `impl_`.
- Namespace names are lowercase: `kysppc`, `mods`, `rules`.
- Compile definitions and preprocessor macros retain uppercase names.

Compatibility vocabulary is deliberate. Packed native records retain their
original type and member names (`TRole::Data`, `TRole::CurrentHP` and others),
word positions, sizes and binary representation. Script handlers retain
`instruct_50` and the other numeric opcode names. Public MCP structures retain
their existing reflected JSON field names, including snake_case fields.
Third-party and platform APIs retain their own spelling.

MCP DTOs use Glaze aggregate reflection. Explicit metadata is reserved for
external enum spellings such as `ActionStatus`. Heterogeneous record observations
have explicitly deleted ordering, avoiding unconstrained `std::variant` comparison
instantiation during MSVC reflection. Role stat dispatch uses a typed `constexpr`
member-pointer table, preserving signed and unsigned packed fields.

## Verification

Native GUI builds expose `rendering_regressions` through CTest. It checks
synthetic sprite pixels, palette changes, transparency, clipping, depth and
frame-command execution through public rendering APIs. It uses offscreen
surfaces and needs no game assets or running game.

`node web/save-backup.test.cjs` checks the browser backup transport with synthetic
packed bytes. It needs no game process.

MCP retains process-local stderr failure reporting without Windows dialogs.
The interactive game retains its normal process behavior.
