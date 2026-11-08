#include "kys_ui.h"
#include "kys_ui_actions.h"
#include <asio/experimental/awaitable_operators.hpp>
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
    std::jthread worker([] { std::this_thread::sleep_for(12ms); key(SDLK_SPACE); });
    auto event = co_await ui.nextEvent();
    check(event && event->value.key.key == SDLK_SPACE, "a worker can wake the SDL loop");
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
    co_await ui.delay(0ms);
    check(!(co_await ui.nextEvent(1ms)), "a ready timer yields to queued animation input before opening the next dialogue");
}

int main()
{
    try
    {
        check(SDL_Init(SDL_INIT_EVENTS), "initialize SDL events");
        actionTranslation();
        {
            UiLoop ui;
            ui.run(concurrentFlow(ui));
            ui.run(timeoutFlow(ui));
            ui.run(workerFlow(ui));
            ui.run(ignoreAnimationInput(ui));
            ui.run(immediateAnimationInput(ui));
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
                ui.run(timer ? delayed(ui, destroyed) : waiting(ui, destroyed));
                throw std::runtime_error("cancellation must be reported");
            }
            catch (const asio::system_error& error)
            {
                check(error.code() == asio::error::operation_aborted, "cancellation reports operation_aborted");
            }
            check(destroyed, "cancellation destroys frame-local rendering guards");
            ui.run(ui.delay(0ms));
        }
        {
            bool destroyed = false;
            UiLoop ui([](SDL_Event) -> SDL_Event { throw std::runtime_error("window failure"); });
            key(SDLK_ESCAPE);
            try { ui.run(waiting(ui, destroyed)); }
            catch (const std::runtime_error& error)
            {
                check(std::string(error.what()) == "window failure", "event-handler failure is preserved");
            }
            check(destroyed, "event-handler failure unwinds the suspended flow");
        }
        {
            UiLoop ui;
            ui.run(modalParent(ui));
            int frames = 0;
            ui.setFrameHandler([&] { if (++frames == 5) key(SDLK_RETURN); });
            ui.run(frameFlow(ui, frames));
            ui.run(ui.nextFrame());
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
