# C++ ownership and naming

The C++ implementation lives in `namespace kysppc`, including its `mods` and
`rules` namespaces. System and third-party headers stay outside that namespace.
Executable entry points remain global; the browser's `web_resize`, `web_back`
and `web_clear_keys` retain C linkage and their existing exported names.
Glaze specializations stay outside the project namespace and qualify their
project types.

## Ownership

`Game` is the authoritative campaign owner. Its private runtime owns campaign
state, content, gameplay RNG state, explicit continuation and presentation
output. Frontends submit complete commands through `Game` and inspect const
`GameView` references. Ordinary menus keep cursor movement, recipient selection
and cancellation local. An outstanding script or battle decision does not
permit a player save.

`GuiContext` borrows its `Game` and owns the frontend session's resources and
navigation cache on the heap. `GuiResources` is noncopyable and releases its SDL
handles on scope exit, including failed startup and quitting inside a menu.
It removes its event watch, stops/destroys the mixer and its tracks, frees audio,
clears presenter caches and surfaces, then closes fonts, textures, renderer,
window and mutex before balancing subsystem initialization. GUI settings,
sprite and portrait caches, title labels, music scheduling and animation
bookkeeping belong to the session rather than process globals. Battle portraits
borrow the persistent portrait cache; generated fallback portraits are owned
by that cache too. Temporary menu backgrounds use `SurfacePtr`.

`Presenter` owns the Web renderer's recorded frames, scaled fonts, glyph images
and textures. It borrows the session resources. Native rendering uses the same
interface with software surfaces. Resource destruction clears this cache before
its fonts or renderer disappear.

Gameplay helpers request the narrowest useful dependency. Read-only queries
usually take `const GameView&`; helpers concerned only with campaign data take
`GameState&` or `const GameState&`. Random draws update the RNG field in that
state. Operations coordinating content, scripts, mechanics and presentation
output still take the internal runtime.

Use classes when they establish a lifetime or protect an invariant, as `Game`,
`GuiResources`, `Presenter` and `GameSaveStore` do. Keep calculations as free
functions. Script and battle progress remains in the explicit continuation in
`GameState`; an executor must not hide additional progress in members or a
native call stack. There is no need for a role/item inheritance hierarchy to
express ownership.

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

Verified on 2026-11-05: the native GUI/MCP and SDL-free backend configurations
built and passed their CTest suites. Real MCP probes passed for script replies,
item and party commands, and save availability; browser backup tests passed.
The WebAssembly build succeeded. A hidden browser loaded a pre-refactor v7
save, rendered the scene and inventory, and completed manual battle input
through round 2. The browser still reported existing MIDI note-off and
Emscripten main-loop timing warnings. The resource lifecycle regression used
offscreen surfaces and verified allocation counts after normal cleanup, a
nested quit and a simulated startup exception.
