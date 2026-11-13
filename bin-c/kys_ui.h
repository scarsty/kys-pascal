#pragma once

#include <asio/awaitable.hpp>
#include <asio/bind_cancellation_slot.hpp>
#include <asio/cancellation_signal.hpp>
#include <asio/co_spawn.hpp>
#include <asio/io_context.hpp>
#include <SDL3/SDL_events.h>
#include <chrono>
#include <deque>
#include <exception>
#include <functional>
#include <memory>
#include <optional>
#include <string>
#include <stdexcept>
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
    static constexpr std::chrono::milliseconds frameInterval{16};
    struct Event { SDL_Event value{}; std::string text; };
    using EventHandler = std::function<SDL_Event(SDL_Event)>;
    explicit UiLoop(EventHandler handler = {}) : handleEvent(std::move(handler)) {}
    UiLoop(const UiLoop&) = delete;
    UiLoop& operator=(const UiLoop&) = delete;
    ~UiLoop() { stop(); }

    UiTask<void> delay(std::chrono::milliseconds duration);
    UiTask<std::optional<Event>> nextEvent(
        std::chrono::milliseconds timeout = std::chrono::milliseconds::max());
    UiTask<void> nextFrame();
    void setFrameHandler(std::function<void()> handler) { frameHandler = std::move(handler); }
    void start(UiTask<void> task);
    bool iterate();
    void enqueueEvent(const SDL_Event& event);
    void cancel();
    void stop();

private:
    struct InputWait;
    asio::io_context context{1};
    asio::cancellation_signal cancellation;
    std::deque<Event> events;
    std::vector<std::weak_ptr<InputWait>> input, frames;
    std::function<void()> frameHandler;
    std::chrono::steady_clock::time_point frameTime;
    bool running = false;
    std::exception_ptr error;
    void poll();
    void dispatchNext();
    void dispatch(SDL_Event event);
    EventHandler handleEvent;
};
}
