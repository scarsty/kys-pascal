#include "kys_ui.h"
#include <asio/redirect_error.hpp>
#include <asio/steady_timer.hpp>
#include <asio/this_coro.hpp>
#include <asio/use_awaitable.hpp>
#include <SDL3/SDL_timer.h>
#include <algorithm>
#include <stdexcept>
#ifdef __EMSCRIPTEN__
#include <emscripten.h>
#endif

namespace kysppc
{
struct UiLoop::InputWait
{
    explicit InputWait(asio::any_io_executor executor) : wake(executor) {}
    asio::steady_timer wake;
    std::optional<Event> event;
};

UiTask<void> UiLoop::delay(std::chrono::milliseconds duration)
{
    asio::steady_timer timer(co_await asio::this_coro::executor);
    timer.expires_after(std::max(duration, std::chrono::milliseconds::zero()));
    co_await timer.async_wait(asio::use_awaitable);
}

UiTask<void> UiLoop::nextFrame()
{
    auto wait = std::make_shared<InputWait>(co_await asio::this_coro::executor);
    wait->wake.expires_at(std::chrono::steady_clock::time_point::max());
    std::erase_if(frames, [](const auto& entry) { return entry.expired(); });
    frames.push_back(wait);
    asio::error_code error;
    co_await wait->wake.async_wait(asio::redirect_error(asio::use_awaitable, error));
    const auto state = co_await asio::this_coro::cancellation_state;
    if (state.cancelled() != asio::cancellation_type::none)
        throw asio::system_error(asio::error::operation_aborted);
    if (error && error != asio::error::operation_aborted) throw asio::system_error(error);
}

UiTask<std::optional<UiLoop::Event>> UiLoop::nextEvent(std::chrono::milliseconds timeout)
{
    auto executor = co_await asio::this_coro::executor;
    if (&executor.context() != &context || !running)
        throw std::logic_error("UI task must be launched through UiLoop::run");
    auto wait = std::make_shared<InputWait>(executor);
    if (timeout == std::chrono::milliseconds::max())
        wait->wake.expires_at(std::chrono::steady_clock::time_point::max());
    else wait->wake.expires_after(std::max(timeout, std::chrono::milliseconds::zero()));
    std::erase_if(input, [](const auto& entry) { return entry.expired(); });
    input.push_back(wait);
    asio::error_code error;
    co_await wait->wake.async_wait(asio::redirect_error(asio::use_awaitable, error));
    const auto cancellation = co_await asio::this_coro::cancellation_state;
    if (cancellation.cancelled() != asio::cancellation_type::none)
        throw asio::system_error(asio::error::operation_aborted);
    if (error && error != asio::error::operation_aborted) throw asio::system_error(error);
    co_return std::move(wait->event);
}

void UiLoop::cancel()
{
    if (running) cancellation.emit(asio::cancellation_type::all);
}

void UiLoop::dispatch(SDL_Event event)
{
    if (handleEvent) event = handleEvent(event);
    // Value input is retained directly; text is copied before SDL can release it.
    // Window/lifecycle events have already been handled, even during timer waits.
    switch (event.type)
    {
    case SDL_EVENT_KEY_DOWN: case SDL_EVENT_KEY_UP:
    case SDL_EVENT_MOUSE_MOTION: case SDL_EVENT_MOUSE_BUTTON_DOWN: case SDL_EVENT_MOUSE_BUTTON_UP:
    case SDL_EVENT_WINDOW_FOCUS_LOST:
    case SDL_EVENT_QUIT:
    case SDL_EVENT_TEXT_INPUT:
        break;
    default: return;
    }
    // Only the focused (most recently registered) waiter consumes this event.
    // Input during a delay is not replayed into a subsequent dialogue/menu.
    while (!input.empty())
    {
        auto wait = input.back().lock();
        input.pop_back();
        if (!wait) continue;
        wait->event.emplace(Event{event, event.type == SDL_EVENT_TEXT_INPUT && event.text.text ? event.text.text : ""});
        if (event.type == SDL_EVENT_TEXT_INPUT) wait->event->value.text.text = nullptr;
        wait->wake.cancel();
        break;
    }
}

void UiLoop::pump(const bool& done)
{
    // Run the newly started task before consuming input, then yield regularly so
    // a busy coroutine producer cannot starve SDL or the browser event loop.
    for (int i = 0; i < 64 && !done && context.poll_one(); ++i) {}
    if (done) return;
    auto now = std::chrono::steady_clock::now();
    if (now >= frameTime)
    {
        frameTime = now + std::chrono::milliseconds(16);
        if (frameHandler) frameHandler();
        for (auto& entry : frames) if (auto wait = entry.lock()) wait->wake.cancel();
        frames.clear();
    }
    SDL_Event event;
    if (SDL_PollEvent(&event))
    {
        dispatch(event);
        return;
    }
#ifdef __EMSCRIPTEN__
    emscripten_sleep(4);
#else
    if (SDL_WaitEventTimeout(&event, 4)) dispatch(event);
#endif
}
}
