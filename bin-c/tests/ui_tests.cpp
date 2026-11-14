#include "kys_ui.h"
#include "kys_ui_actions.h"
#include "kys_backend.h"
#include "kys_gui_context.h"
#include <asio/experimental/awaitable_operators.hpp>
#include <asio/post.hpp>
#include <asio/this_coro.hpp>
#include <asio/use_awaitable.hpp>
#include <SDL3/SDL.h>
#include <iostream>
#include <stdexcept>
#include <thread>

using namespace kysppc;
using namespace std::chrono_literals;
using namespace asio::experimental::awaitable_operators;

void check(bool condition, const char* message)
{
    if (!condition) throw std::runtime_error(message);
}
void key(SDL_Keycode code)
{
    SDL_Event event{};
    event.type = SDL_EVENT_KEY_UP;
    event.key.key = code;
    check(SDL_PushEvent(&event), "queue test input");
}
struct Lifetime
{
    bool& destroyed;
    ~Lifetime() { destroyed = true; }
};

// Test driver for the same start/event/iteration boundary used by SDL callbacks.
void runUi(UiLoop& ui, UiTask<void> task)
{
    ui.start(std::move(task));
    for (;;)
    {
        SDL_Event event;
        while (SDL_PollEvent(&event)) ui.enqueueEvent(event);
        if (!ui.iterate()) return;
        SDL_Delay(1);
    }
}

void actionTranslation()
{
    SDL_Event event{};
    event.type = SDL_EVENT_KEY_DOWN;
    event.key.key = SDLK_RETURN;
    check(translateUiAction(event).kind == UiActionKind::None, "confirm waits for release");
    event.type = SDL_EVENT_KEY_UP;
    check(translateUiAction(event).kind == UiActionKind::Confirm, "Return confirms");
    event.key.key = SDLK_SPACE;
    check(translateUiAction(event).kind == UiActionKind::Confirm, "Space confirms");
    event.key.key = SDLK_KP_ENTER;
    check(translateUiAction(event).kind == UiActionKind::Confirm, "keypad Enter confirms");
    event.key.key = SDLK_UP;
    check(translateUiAction(event).kind == UiActionKind::None, "menu navigation ignores arrow release");
    check(translateUiAction(event, {.navigation = UiNavigation::Release}).dy == -1, "release navigation retains direction");
    check(translateUiAction(event, {.navigation = UiNavigation::Movement}).kind == UiActionKind::StopMoving, "exploration gets movement release");
    event.type = SDL_EVENT_KEY_DOWN;
    event.key.repeat = true;
    const auto move = translateUiAction(event);
    check(move.kind == UiActionKind::Navigate && move.dy == -1 && move.repeat, "menu navigation retains key repeat");
    event.type = SDL_EVENT_KEY_UP;
    event.key.key = SDLK_RETURN;
    check(translateUiAction(event, {.enter = UiActionKind::Interact}).kind == UiActionKind::Interact, "exploration binds activation to interaction");
    event.key.key = SDLK_ESCAPE;
    check(translateUiAction(event).kind == UiActionKind::Cancel, "Escape cancels");
    event = {};
    event.type = SDL_EVENT_MOUSE_BUTTON_UP;
    event.button.button = SDL_BUTTON_RIGHT;
    check(translateUiAction(event).kind == UiActionKind::Cancel, "right click shares cancellation");
    event.button.button = SDL_BUTTON_LEFT;
    event.button.x = 600; event.button.y = 240;
    const auto point = translateUiAction(event, {}, 0.5f, 0.5f);
    check(point.kind == UiActionKind::Confirm && point.fromPointer() && point.x == 300 && point.y == 120, "pointer confirmation retains scaled event coordinates");
    check(translateUiAction(event, {.primary = UiActionKind::Point}).kind == UiActionKind::Point, "exploration keeps pointer targeting distinct");
    event.type = SDL_EVENT_MOUSE_MOTION;
    event.motion.x = 600; event.motion.y = 240;
    check(translateUiAction(event, {}, 0.5f, 0.5f).x == 300, "pointer motion uses the same UI space");
    event = {}; event.type = SDL_EVENT_WINDOW_FOCUS_LOST;
    check(translateUiAction(event).kind == UiActionKind::FocusLost, "focus loss reaches movement controls");
}

UiTask<int> sequentialFlow(UiLoop& ui, bool& backgroundFinished, std::thread::id main)
{
    co_await ui.delay(1ms);
    auto event = co_await ui.nextEvent();
    check(std::this_thread::get_id() == main, "input resumes on the SDL thread");
    check(backgroundFinished, "a sibling task runs while the UI awaits input");
    check(event && event->value.key.key == SDLK_RETURN, "the awaited event retains its value");
    co_await ui.delay(1ms);
    co_return 7;
}
UiTask<void> producer(UiLoop& ui, bool& finished)
{
    co_await ui.delay(12ms);
    finished = true;
    key(SDLK_RETURN);
}
UiTask<void> concurrentFlow(UiLoop& ui)
{
    bool finished = false;
    const auto result = co_await (sequentialFlow(ui, finished, std::this_thread::get_id()) && producer(ui, finished));
    check(result == 7, "nested awaitable returns a result");
}
UiTask<void> waiting(UiLoop& ui, bool& destroyed)
{
    Lifetime lifetime{destroyed};
    co_await ui.nextEvent();
    throw std::runtime_error("cancelled UI must not continue");
}
UiTask<void> delayed(UiLoop& ui, bool& destroyed)
{
    Lifetime lifetime{destroyed};
    co_await ui.delay(5s);
    throw std::runtime_error("cancelled timer must not continue");
}
UiTask<void> timeoutFlow(UiLoop& ui)
{
    auto event = co_await ui.nextEvent(1ms);
    check(!event, "an input timeout does not return stale input");
    key(SDLK_SPACE);
    event = co_await ui.nextEvent();
    check(event && event->value.key.key == SDLK_SPACE, "timed-out waiter does not steal later input");
}
UiTask<void> workerFlow(UiLoop& ui)
{
    auto main = std::this_thread::get_id();
    std::jthread worker([&ui]
    {
        std::this_thread::sleep_for(12ms);
        SDL_Event event{};
        event.type = SDL_EVENT_KEY_UP;
        event.key.key = SDLK_SPACE;
        ui.enqueueEvent(event);
    });
    auto event = co_await ui.nextEvent();
    check(event && event->value.key.key == SDLK_SPACE, "an off-thread SDL callback posts input to the UI executor");
    check(main == std::this_thread::get_id(), "worker completion does not move the UI to a worker");
}
UiTask<void> modalChild(UiLoop& ui)
{
    key(SDLK_SPACE);
    auto event = co_await ui.nextEvent();
    check(event && event->value.key.key == SDLK_SPACE, "modal screen owns its input");
}
UiTask<void> modalParent(UiLoop& ui)
{
    co_await modalChild(ui);
    key(SDLK_RETURN);
    auto event = co_await ui.nextEvent();
    check(event && event->value.key.key == SDLK_RETURN, "modal input does not leak to its parent");
}
UiTask<void> frameFlow(UiLoop& ui, int& frames)
{
    const int before = frames;
    co_await ui.delay(40ms);
    check(frames > before, "session frames continue during timers");
    const int waiting = frames;
    auto event = co_await ui.nextEvent();
    check(frames > waiting && event, "session frames continue while a modal waits for input");
    co_await ui.nextFrame();
}
UiTask<void> ignoreAnimationInput(UiLoop& ui)
{
    key(SDLK_SPACE);
    co_await ui.delay(12ms);
    check(!(co_await ui.nextEvent(1ms)), "animation input cannot dismiss a later dialogue");
}
UiTask<void> immediateAnimationInput(UiLoop& ui)
{
    key(SDLK_SPACE);
    co_await ui.nextFrame();
    check(!(co_await ui.nextEvent(1ms)), "presenting a frame yields to queued animation input before opening the next dialogue");
}

UiTask<void> queuedInput(UiLoop& ui, bool& started)
{
    started = true;
    auto first = co_await ui.nextEvent();
    auto second = co_await ui.nextEvent();
    check(first && first->value.key.key == SDLK_RETURN && second && second->text == "copied",
        "batched callback events resume consumers in order and own text bytes");
}

UiTask<void> busyFlow(int& steps, bool& destroyed)
{
    Lifetime lifetime{destroyed};
    const auto executor = co_await asio::this_coro::executor;
    for (;;)
    {
        ++steps;
        co_await asio::post(executor, asio::use_awaitable);
    }
}

void callbackLifecycle()
{
    UiLoop ui;
    ui.start(ui.delay(0ms));
    check(!ui.iterate(), "zero duration completes without waiting for a platform frame");
    bool started = false;
    ui.start(queuedInput(ui, started));
    check(!started, "starting returns before the platform begins iterating");
    SDL_Event event{};
    event.type = SDL_EVENT_KEY_UP;
    event.key.key = SDLK_RETURN;
    ui.enqueueEvent(event);
    char text[] = "copied";
    event = {};
    event.type = SDL_EVENT_TEXT_INPUT;
    event.text.text = text;
    ui.enqueueEvent(event);
    text[0] = 'X';
    while (ui.iterate()) {}
    check(started, "platform iteration starts the root flow");

    bool destroyed = false;
    ui.start(waiting(ui, destroyed));
    check(ui.iterate(), "a suspended root returns control to the platform");
    ui.stop();
    check(destroyed, "platform shutdown unwinds the flow before destroying its owners");

    int steps = 0, frames = 0;
    destroyed = false;
    ui.setFrameHandler([&] { ++frames; });
    ui.start(busyFlow(steps, destroyed));
    check(ui.iterate() && steps > 0 && frames > 0,
        "continuously ready work cannot prevent a frame or return to SDL");
    ui.stop();
    check(destroyed, "busy work is cancelled during platform shutdown");
}

struct InputFixture
{
    Game game;
    GuiPreferences preferences;
    AudioPlayer audio;
    GuiAnimationState animation;
    GuiDisplayState display;
    GuiRenderer render{game.view(), display, animation, preferences, audio};
    GuiInput input{render, preferences, audio};
    GuiSessionCallbacks callbacks;
    GuiMenus menus{game, render, input, preferences, audio, callbacks};
};

void enqueue(UiLoop& ui, uint32_t type, SDL_Keycode key = SDLK_ESCAPE)
{
    SDL_Event event{};
    event.type = type;
    event.key.key = key;
    ui.enqueueEvent(event);
}

UiTask<void> quitPrompt(GuiInput& input, bool& prompted)
{
    prompted = true;
    check(co_await input.nextEvent(), "quit confirmation awaits its own input");
    check(input.event().key.key == SDLK_ESCAPE, "quit confirmation can be declined");
}

UiTask<void> presentationDelay(GuiInput& input, std::chrono::milliseconds duration,
    bool& completed, bool& destroyed)
{
    Lifetime guard{destroyed};
    co_await input.delay(duration);
    completed = true;
}

UiTask<void> retainedMovementInput(GuiInput& input)
{
    co_await input.waitForInput(0ms);
    check(co_await input.nextEvent(1ms), "zero-speed movement retains the press");
    check(input.event().type == SDL_EVENT_KEY_DOWN, "movement press stays first");
    check(co_await input.nextEvent(1ms), "zero-speed movement retains the release");
    check(input.event().type == SDL_EVENT_KEY_UP, "movement release stays second");
}

UiTask<void> discardPresentationInput(GuiInput& input)
{
    enqueue(input.tasks(), SDL_EVENT_KEY_UP, SDLK_SPACE);
    co_await input.delay(0ms);
    check(!co_await input.nextEvent(1ms), "zero-duration presentation shows a frame and discards animation input");
}

void inputWaits()
{
    InputFixture fixture;
    auto& input = fixture.input;
    auto& ui = input.tasks();
    bool prompted = false, completed = false, destroyed = false;
    input.setQuitHandler([&] { return quitPrompt(input, prompted); });
    for (const auto duration : {std::chrono::duration_cast<std::chrono::milliseconds>(1h), 200ms})
    {
        prompted = completed = destroyed = false;
        ui.start(presentationDelay(input, duration, completed, destroyed));
        check(ui.iterate(), "presentation waits for a frame");
        SDL_Delay(20);
        check(ui.iterate(), "presentation suspends until its deadline or input");
        enqueue(ui, SDL_EVENT_QUIT);
        check(ui.iterate() && prompted && !completed, "quit wakes a long delay in the same iteration");
        if (duration == 200ms) SDL_Delay(220);
        enqueue(ui, SDL_EVENT_KEY_UP);
        const bool running = ui.iterate();
        if (duration == 200ms)
            check(!running && completed, "declining quit resumes the original deadline without restarting the delay");
        else
        {
            check(running && !completed, "declining quit keeps the remaining delay pending");
            ui.stop();
        }
        check(destroyed, "delay completion or cancellation unwinds local guards");
    }

    ui.start(retainedMovementInput(input));
    check(ui.iterate(), "zero-speed movement suspends instead of repeatedly yielding");
    enqueue(ui, SDL_EVENT_KEY_DOWN, SDLK_RIGHT);
    enqueue(ui, SDL_EVENT_KEY_UP, SDLK_RIGHT);
    const auto deadline = std::chrono::steady_clock::now() + 1s;
    while (ui.iterate())
    {
        check(std::chrono::steady_clock::now() < deadline, "movement input completes within its tick");
        SDL_Delay(1);
    }
    runUi(ui, discardPresentationInput(input));
}

UiTask<void> menuResult(UiTask<int> task, int& result)
{
    result = co_await std::move(task);
}

void menuInput()
{
    InputFixture fixture;
    fixture.preferences.resolutionX = fixture.render.screenWidth();
    fixture.preferences.resolutionY = fixture.render.screenHeight();
    auto& ui = fixture.input.tasks();
    auto& menus = fixture.menus;
    const std::string options[] = {"First", "Second", "Third", "Fourth", "Fifth"};
    const bool disabled[] = {false, true, false, false, false};
    int result = -2;
    auto open = [&](UiTask<int> task)
    {
        result = -2;
        ui.start(menuResult(std::move(task), result));
        check(ui.iterate(), "menu opens and awaits input");
    };
    auto pointer = [&](float x, float y, uint32_t type = SDL_EVENT_MOUSE_BUTTON_UP)
    {
        SDL_Event event{};
        event.type = type;
        if (type == SDL_EVENT_MOUSE_MOTION) { event.motion.x = x; event.motion.y = y; }
        else { event.button.button = SDL_BUTTON_LEFT; event.button.x = x; event.button.y = y; }
        fixture.input.enqueueEvent(event);
    };

    open(menus.commonMenu(100, 100, 100, options));
    pointer(110, 126);
    check(!ui.iterate() && result == 1, "basic menu selects the clicked row without preceding motion");
    open(menus.commonMenu(100, 100, 100, options, 2));
    pointer(20, 20);
    check(ui.iterate() && result == -2, "a click outside the basic menu leaves it open");
    enqueue(ui, SDL_EVENT_KEY_UP, SDLK_RETURN);
    check(!ui.iterate() && result == 2, "keyboard confirmation preserves the selected row");

    const std::span<const std::string, 2> pair(options, 2);
    open(menus.commonMenu2(100, 100, 100, pair));
    pointer(110, 110, SDL_EVENT_MOUSE_MOTION);
    pointer(175, 110);
    check(!ui.iterate() && result == 1, "horizontal menu uses click coordinates instead of the earlier hover");
    open(menus.commonMenu2(100, 100, 100, pair));
    pointer(200, 110);
    check(ui.iterate(), "horizontal menu rejects its outside edge");
    pointer(175, 110, SDL_EVENT_MOUSE_MOTION);
    enqueue(ui, SDL_EVENT_KEY_UP, SDLK_RETURN);
    check(!ui.iterate() && result == 1, "horizontal hover and keyboard confirmation still work");

    open(menus.commonGridMenu(100, 100, 2, 50, 2, options, disabled));
    pointer(175, 110);
    check(ui.iterate() && result == -2, "clicking a disabled grid item cannot activate the prior selection");
    pointer(110, 132);
    check(!ui.iterate() && result == 2, "grid menu selects the clicked cell without preceding motion");
    open(menus.commonGridMenu(100, 100, 2, 50, 2, options));
    enqueue(ui, SDL_EVENT_KEY_DOWN, SDLK_PAGEDOWN);
    check(ui.iterate(), "grid menu scrolls to its next page");
    pointer(175, 132);
    pointer(110, 147);
    check(ui.iterate() && result == -2, "grid menu rejects empty cells and padding below the visible rows");
    pointer(175, 110);
    check(!ui.iterate() && result == 3, "grid click selection includes the current scroll offset");

    fixture.preferences.cellPhone = 1;
    open(menus.commonGridMenu(100, 100, 2, 50, 2, options));
    pointer(175, 110);
    check(ui.iterate() && result == -2, "phone-mode grid still ignores pointer confirmation");
    enqueue(ui, SDL_EVENT_KEY_DOWN, SDLK_RIGHT);
    enqueue(ui, SDL_EVENT_KEY_UP, SDLK_RETURN);
    check(!ui.iterate() && result == 1, "phone-mode grid keeps keyboard navigation and confirmation");
    check(fixture.display.layers.empty(), "finished menus release their paint layers");
}

void frameOwnership()
{
    UiLoop owner, other;
    for (const bool active : {false, true})
    {
        if (active) { owner.start(owner.nextFrame()); owner.iterate(); }
        other.start(owner.nextFrame());
        bool rejected = false;
        try { other.iterate(); }
        catch (const std::logic_error&) { rejected = true; }
        check(rejected, "frame waits reject a foreign executor, including while the owning loop is running");
        other.stop();
        owner.stop();
    }
}

void inputLifecycle()
{
    InputFixture fixture;
    auto& input = fixture.input;
    auto& ui = input.tasks();
    bool destroyed = false;
    ui.start(waiting(ui, destroyed));
    check(ui.iterate(), "lifecycle test keeps a root suspended");
    for (const auto type : {SDL_EVENT_DID_ENTER_BACKGROUND, SDL_EVENT_DID_ENTER_FOREGROUND})
    {
        SDL_Event event{};
        event.type = type;
        input.setEventType(SDL_EVENT_USER);
        input.enqueueEvent(event);
        check(ui.iterate() && input.event().type == SDL_EVENT_USER,
            "SDL-thread lifecycle handling is immediate and is not replayed through the UI queue");
        std::jthread worker([&] { input.enqueueEvent(event); });
        worker.join();
        check(input.event().type == SDL_EVENT_USER, "worker lifecycle delivery leaves UI-owned state untouched");
        check(ui.iterate() && input.event().type == type, "worker lifecycle delivery runs through the UI executor");
    }
    ui.stop();
    check(destroyed, "lifecycle notifications leave the suspended root cancellable");
}

UiTask<void> closeFlow(GuiInput& input, bool& destroyed)
{
    Lifetime lifetime{destroyed};
    co_await input.nextEvent();
}

void repeatedClose()
{
    InputFixture fixture;
    auto& input = fixture.input;
    auto& ui = input.tasks();
    input.setQuitHandler([&] { return fixture.menus.quitConfirm(); });
    bool destroyed = false;
    ui.start(closeFlow(input, destroyed));
    check(ui.iterate(), "close test keeps a root suspended");
    enqueue(ui, SDL_EVENT_QUIT);
    check(ui.iterate() && !fixture.display.layers.empty(), "first close opens a confirmation");
    enqueue(ui, SDL_EVENT_KEY_UP, SDLK_ESCAPE);
    check(ui.iterate() && fixture.display.layers.empty(), "cancelling close removes the prompt");
    enqueue(ui, SDL_EVENT_QUIT);
    check(ui.iterate(), "close confirmation can be reopened");
    enqueue(ui, SDL_EVENT_QUIT);
    bool exited = false;
    try { ui.iterate(); }
    catch (const GuiExit&) { exited = true; }
    check(exited && destroyed && fixture.display.layers.empty(), "a second close exits and unwinds modal layers");
}

int main()
{
    try
    {
        check(SDL_Init(SDL_INIT_EVENTS), "initialize SDL events");
        actionTranslation();
        callbackLifecycle();
        inputWaits();
        menuInput();
        frameOwnership();
        inputLifecycle();
        repeatedClose();
        {
            UiLoop ui;
            runUi(ui, concurrentFlow(ui));
            runUi(ui, timeoutFlow(ui));
            runUi(ui, workerFlow(ui));
            runUi(ui, ignoreAnimationInput(ui));
            runUi(ui, immediateAnimationInput(ui));
        }
        for (bool timer : {false, true})
        {
            bool destroyed = false;
            UiLoop* active = nullptr;
            UiLoop ui([&](SDL_Event event) { active->cancel(); return event; });
            active = &ui;
            key(SDLK_ESCAPE);
            try
            {
                runUi(ui, timer ? delayed(ui, destroyed) : waiting(ui, destroyed));
                throw std::runtime_error("cancellation must be reported");
            }
            catch (const asio::system_error& error)
            {
                check(error.code() == asio::error::operation_aborted, "cancellation reports operation_aborted");
            }
            check(destroyed, "cancellation destroys frame-local rendering guards");
            runUi(ui, ui.delay(0ms));
        }
        {
            bool destroyed = false;
            UiLoop ui([](SDL_Event) -> SDL_Event { throw std::runtime_error("window failure"); });
            key(SDLK_ESCAPE);
            try { runUi(ui, waiting(ui, destroyed)); }
            catch (const std::runtime_error& error)
            {
                check(std::string(error.what()) == "window failure", "event-handler failure is preserved");
            }
            check(destroyed, "event-handler failure unwinds the suspended flow");
            runUi(ui, ui.delay(0ms));
        }
        {
            UiLoop ui;
            runUi(ui, modalParent(ui));
            int frames = 0;
            ui.setFrameHandler([&] { if (++frames == 5) key(SDLK_RETURN); });
            runUi(ui, frameFlow(ui, frames));
            runUi(ui, ui.nextFrame());
            check(frames > 5, "the session executor can enter another root flow");
        }
        SDL_Quit();
        std::cout << "UI coroutine regressions passed\n";
        return 0;
    }
    catch (const std::exception& error)
    {
        std::cerr << error.what() << '\n';
        SDL_Quit();
        return 1;
    }
}
