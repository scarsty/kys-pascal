# SDL UI coroutines with standalone Asio

The GUI uses standalone Asio from vcpkg (`asio`) for coroutine frames,
composition, timers, exception propagation and cancellation. `UiTask<T>` is an
alias for `asio::awaitable<T>`; there is no project-specific coroutine promise
or task implementation. Asio's optional `coroutine` feature is unnecessary.

## Writing a flow

`GuiSession` exposes owning, awaitable operations:

```cpp
using namespace kysppc;
using namespace std::chrono_literals;

UiTask<int> shopFlow(GuiSession& ui)
{
    co_await ui.dialogue("Would you like to buy something?");
    const auto choice = co_await ui.menu({"Buy", "Leave"});
    if (choice == 0)
    {
        co_await ui.dialogue("Thank you!");
        co_await ui.delay(300ms);
        co_await ui.fade(true);
    }
    co_return choice; // Menu cancellation returns -1.
}
```

The complete, buildable example is `bin-c/examples/ui_flow.cpp`. Enable
`KYS_BUILD_UI_DEMO=ON` in a native GUI CMake build, build `kys_ui_demo`, and run
it with the path to a complete game-data directory as its first argument.
It displays the real dialogue and menu widgets without starting a campaign or
saving anything. It needs the same runtime DLLs as the normal game executable.

An embedding caller owns its game and session in SDL's application state:

```cpp
// SDL_AppInit: initialize, then schedule a root UiTask<void> and return.
app.ui.initialize();
app.ui.startFlow(applicationFlow(app.ui));
// SDL_AppEvent: copy events onto the UI executor.
app.ui.enqueueEvent(*event);
// SDL_AppIterate: advance ready work and return to SDL.
return app.ui.iterate() ? SDL_APP_CONTINUE : SDL_APP_SUCCESS;
```

The session must outlive its flow. `initialize()` is called once per session.
Normal gameplay uses `start(phoneMode)`, which initializes and schedules the
title/game coroutine. Within a coroutine, compose child operations and receive
their results with `co_await`. The root returns void; handle its result inside
that coroutine. `iterate()` returns false when the root finishes and rethrows
its exception on failure. Destroy the session in `SDL_AppQuit`; it cancels and
finishes the root before destroying the UI objects borrowed by its frames.

`animate(SceneAnimationEvent)` owns an exclusive scene snapshot and awaits its
camera, walking or sprite animation. `present(vector<PresentationEvent>)` owns
and plays a batch in order. Move existing batches/snapshots into these APIs:
their payloads are deliberately move-only. Text, menu options and callbacks are
also retained in coroutine frames across suspension. Painter guards remain
alive while waiting and remove their layers when the coroutine exits.

## SDL and scheduling

`GuiInput` owns one `UiLoop` and one Asio `io_context` for the session.
Normal gameplay starts the title/game coroutine once. Menus, character
creation, exploration, item/party flows, text/number entry and battle selection
all compose with `co_await`; they never start child event pumps. Starting a second
root while one is running is rejected. An embedding caller can start another
root after the previous root finishes, reusing the same executor.

SDL owns the native and browser loops through `SDL_MAIN_USE_CALLBACKS`.
`SDL_AppInit` schedules work without executing the UI flow. `SDL_AppEvent`
posts owning event copies, including text bytes, to Asio. The input queue belongs
to the UI executor; each delivery posts the next delivery so the input consumer
can resume between events. `SDL_AppIterate` runs bounded batches of ready handlers
around a frame update before returning to SDL. Frame waiters registered during
an iteration wait until a later iteration, allowing SDL to deliver pending input
before an animation continues into the next interaction.
Native callbacks are limited to 60 Hz; the browser uses SDL's animation-frame
driver. There is no application-owned SDL polling or sleep loop. The browser
retains Asyncify for synchronous resource reads; its Asio target defines
`ASIO_DISABLE_THREADS`. Rendering and coroutine resumption stay on the main
thread. No worker touches UI state.

Window and normalized controller events pass through the global handler once.
Owned input is delivered to the newest pending waiter. Awaiting a modal child
suspends its caller, leaving only the child waiting for input. Background tasks
should not compete for input. Text input is copied out of SDL-owned memory
before suspension. Exploration retains input between movement ticks, while
presentation delays discard input so a key pressed during animation cannot
silently dismiss the next dialogue. Quit confirmation is awaited by the active
flow at input/timer suspension points, with no nested event pump. Presentation
delays await an input event or their remaining deadline, discarding ordinary
input and handling quit requests as soon as they arrive. They do not poll a quit
flag on short timer slices. Movement waits use the same operation and retain
input; a zero movement-delay setting uses one 16 ms frame interval. A low-level
`UiLoop::delay(0ms)` completes immediately;
use `nextFrame()` explicitly when a flow needs a presentation boundary.

Cancellation and exceptions unwind frame-local painter guards before escaping
the iteration boundary. `UiLoop::cancel()` cancels the root and reports
`operation_aborted`. Operations must honor Asio cancellation; the adapter cannot
make an arbitrary third-party awaitable cancellable.

## Input actions

Controls await semantic input through `GuiInput::nextAction()`:

```cpp
while (auto action = co_await input.nextAction())
{
    switch (action->kind)
    {
    case UiActionKind::Navigate:
        selected = (selected + action->dy + count) % count;
        render.requestFrame();
        break;
    case UiActionKind::Confirm: co_return selected;
    case UiActionKind::Cancel: co_return -1;
    default: break;
    }
}
```

The SDL adapter normalizes controller/keypad input first. The pure translator in
`kys_ui_actions.h` maps those events to navigation, confirmation, cancellation,
interaction, text and pointer actions. Selection rules, disabled options and
pointer hit testing belong to the consuming control. Pointer actions retain
their event coordinates in logical UI space, and actions retain their source
and key-repeat flag where controls need them.

`UiBindings` expresses local differences: ordinary menus navigate on key press,
title/battle menus on release, and exploration receives both navigation and
`StopMoving`. Exploration binds Enter/Space to `Interact` and primary clicks to
`Point`; character creation binds Space to `Reroll`. These are small control
policies rather than a user key-remapping framework. Existing joystick and
phone input still enter through the same SDL adapter.

`nextAction(bindings, timeout)` returns an optional action, skips irrelevant
events and retains one overall timeout. A zero timeout polls queued input.
Most controls no longer inspect SDL event types or physical keys. Script requests
for an exact key use `releasedKey()` to preserve their original key values and
pointer compatibility; numeric entry retains digit/sign/delete key values.
Held confirmation and movement are queried through `GuiInput`. No additional
event loop, dispatcher or scheduler is introduced by this translation.

## Frames and ambient animation

The session frame driver owns composition and `SDL_RenderPresent`. It services
frames at a maximum cadence of roughly 60 Hz and presents only requested frames.
Adding/removing a scoped layer or background requests a frame automatically.
Changes to an existing UI model call `render.requestFrame()`; these are cheap,
coalesced invalidations, not immediate drawing or presentation.

`updateAllScreen()` has been removed. Widgets no longer flush the renderer.
`GuiInput::delay` awaits the next frame before continuing, so even a presentation
step with a zero or very short delay becomes visible. `UiLoop::nextFrame()` is
also available to compose custom animation sequencing directly.

The driver advances world clouds every 40 ms and palette/water and ambient scene
sprites every 200 ms, including while menus, dialogues or HTML text input are
open. It does not advance movement, scripts or battles on the player's behalf.
Animation preferences still apply. Scoped presentation backgrounds own their
snapshots and frames, so ambient updates do not overwrite scripted animations.
Map/depth caches and dirty checks remain in the renderer. Resource loading stays
synchronous; it can still pause the thread while a resource is being loaded.
The browser's text dialog now starts its promise without blocking the scheduler
and the coroutine awaits its result while frames continue.

For concurrent work within a flow, obtain its executor with
`co_await asio::this_coro::executor` and use Asio composition/cancellation.
`tests/ui_tests.cpp` demonstrates structured concurrent awaitables with Asio's
experimental awaitable operators. Join child work before returning; avoid
detached tasks borrowing a flow's locals. CPU-heavy or blocking work still
needs a worker executor and an explicit return to the UI executor before
touching SDL. No file-loading or CPU job has been moved to a worker here.

Gameplay decisions, script/battle continuations and packed saves remain owned
by `Game`. UI coroutine frames hold transient presentation state and are not
saveable game continuations.

## Verification

With `BUILD_TESTING=ON`, CTest's `ui_coroutines` covers sequential return values,
semantic action translation, concurrent timers/input, worker event wakeups,
main-thread resumption, callback event batching/text ownership, deferred startup,
shutdown cleanup, timeouts,
discarding animation input, cancellation/frame destruction, event-handler
exceptions, awaited modal input routing and the session frame clock continuing
during timer and input waits. `rendering_regressions` checks existing rendering
behavior. These tests do not need game assets or an interactive display.
