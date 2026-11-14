#include "kys_ui.h"
#include <asio/post.hpp>
#include <asio/redirect_error.hpp>
#include <asio/steady_timer.hpp>
#include <asio/this_coro.hpp>
#include <asio/use_awaitable.hpp>
#include <algorithm>
#include <stdexcept>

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
    if (duration <= std::chrono::milliseconds::zero()) co_return;
    asio::steady_timer timer(co_await asio::this_coro::executor);
    timer.expires_after(duration);
    co_await timer.async_wait(asio::use_awaitable);
}

UiTask<void> UiLoop::nextFrame()
{
    auto executor = co_await asio::this_coro::executor;
    if (&executor.context() != &context || !running)
        throw std::logic_error("UI task must be launched through UiLoop::start");
    auto wait = std::make_shared<InputWait>(executor);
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
        throw std::logic_error("UI task must be launched through UiLoop::start");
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

void UiLoop::start(UiTask<void> task)
{
    if (running) throw std::logic_error("Compose UI tasks with co_await; UiLoop::start cannot nest");
    stop(); // Drain the previous root's pending input handoffs before reuse.
    context.restart();
    error = nullptr;
    running = true;
    frameTime = std::chrono::steady_clock::now();
    asio::co_spawn(context, std::move(task), asio::bind_cancellation_slot(cancellation.slot(),
        [this](std::exception_ptr failure) { error = failure; running = false; }));
}

void UiLoop::stop()
{
    cancel();
    running = false;
    context.run(); // Finish cancellation before borrowed UI state is destroyed.
    events.clear();
}

void UiLoop::enqueueEvent(const SDL_Event& event)
{
    Event copy{event, event.type == SDL_EVENT_TEXT_INPUT && event.text.text ? event.text.text : ""};
    if (event.type == SDL_EVENT_TEXT_INPUT) copy.value.text.text = nullptr;
    // SDL_AppEvent can run on the thread that pushed the event.
    asio::post(context, [this, copy = std::move(copy)]() mutable
    {
        const bool idle = events.empty();
        events.push_back(std::move(copy));
        if (idle) dispatchNext();
    });
}

void UiLoop::dispatchNext()
{
    if (!running || events.empty()) return;
    auto& event = events.front();
    if (event.value.type == SDL_EVENT_TEXT_INPUT) event.value.text.text = event.text.c_str();
    dispatch(event.value);
    // Resume the input consumer before dispatching another event.
    asio::post(context, [this] { events.pop_front(); dispatchNext(); });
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

void UiLoop::poll()
{
    for (int i = 0; i < 64 && running && context.poll_one(); ++i) {}
}

bool UiLoop::iterate()
{
    try
    {
        const auto now = std::chrono::steady_clock::now();
        // Only waiters from an earlier SDL iteration can receive this frame.
        auto ready = now >= frameTime ? std::exchange(frames, {}) : decltype(frames){};
        poll();
        if (running && now >= frameTime)
        {
            frameTime = now + frameInterval;
            if (frameHandler) frameHandler();
            for (auto& entry : ready) if (auto wait = entry.lock()) wait->wake.cancel();
            poll();
        }
    }
    catch (...)
    {
        stop();
        throw;
    }
    if (error) std::rethrow_exception(std::exchange(error, nullptr));
    return running;
}
}
