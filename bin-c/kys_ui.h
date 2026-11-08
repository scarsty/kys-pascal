#pragma once

#include <asio/awaitable.hpp>
#include <asio/bind_cancellation_slot.hpp>
#include <asio/cancellation_signal.hpp>
#include <asio/co_spawn.hpp>
#include <asio/io_context.hpp>
#include <SDL3/SDL_events.h>
#include <chrono>
#include <exception>
#include <functional>
#include <memory>
#include <optional>
#include <string>
#include <stdexcept>
#include <type_traits>
#include <utility>
#include <vector>

namespace kysppc
{
template<class T = void> using UiTask = asio::awaitable<T>;

// One session executor and frame clock on the SDL thread. Enter once at the
// application boundary; modal interactions compose with co_await.
class UiLoop
{
public:
    struct Event { SDL_Event value{}; std::string text; };
    using EventHandler = std::function<SDL_Event(SDL_Event)>;
    explicit UiLoop(EventHandler handler = {}) : handleEvent(std::move(handler)) {}
    UiLoop(const UiLoop&) = delete;
    UiLoop& operator=(const UiLoop&) = delete;

    UiTask<void> delay(std::chrono::milliseconds duration);
    UiTask<std::optional<Event>> nextEvent(
        std::chrono::milliseconds timeout = std::chrono::milliseconds::max());
    UiTask<void> nextFrame();
    void setFrameHandler(std::function<void()> handler) { frameHandler = std::move(handler); }
    void cancel();

    template<class T> T run(UiTask<T> task)
    {
        if (running) throw std::logic_error("Compose UI tasks with co_await; UiLoop::run cannot nest");
        running = true;
        struct Reset { bool& value; ~Reset() { value = false; } } reset{running};
        context.restart();
        frameTime = std::chrono::steady_clock::now();
        bool done = false;
        std::exception_ptr error;
        std::optional<std::conditional_t<std::is_void_v<T>, bool, T>> result;
        if constexpr (std::is_void_v<T>)
            asio::co_spawn(context, std::move(task),
                asio::bind_cancellation_slot(cancellation.slot(),
                    [&](std::exception_ptr failure) { error = failure; done = true; }));
        else
            asio::co_spawn(context, std::move(task),
                asio::bind_cancellation_slot(cancellation.slot(),
                    [&](std::exception_ptr failure, T value) {
                        error = failure;
                        if (!failure) result.emplace(std::move(value));
                        done = true;
                    }));
        try
        {
            while (!done) pump(done);
        }
        catch (...)
        {
            // Unwind suspended UI layers before their owning screen disappears.
            auto failure = std::current_exception();
            cancellation.emit(asio::cancellation_type::all);
            while (!done && context.poll_one()) {}
            std::rethrow_exception(failure);
        }
        if (error) std::rethrow_exception(error);
        if constexpr (!std::is_void_v<T>) return std::move(*result);
    }

private:
    struct InputWait;
    asio::io_context context{1};
    asio::cancellation_signal cancellation;
    std::vector<std::weak_ptr<InputWait>> input, frames;
    std::function<void()> frameHandler;
    std::chrono::steady_clock::time_point frameTime;
    bool running = false;
    void pump(const bool& done);
    void dispatch(SDL_Event event);
    EventHandler handleEvent;
};
}
