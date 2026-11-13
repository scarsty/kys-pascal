#include "kys_gui_context.h"
#include <iostream>

#define SDL_MAIN_USE_CALLBACKS 1
#include <SDL3/SDL_main.h>

using namespace kysppc;
using namespace std::chrono_literals;

// This uses the same dialogue, menu and timer implementations as the game.
UiTask<void> shopFlow(GuiSession& ui)
{
    co_await ui.dialogue("Would you like to buy something?");
    const auto choice = co_await ui.menu({"Buy", "Leave"});
    if (choice == 0)
    {
        co_await ui.dialogue("Thank you! The next pause uses an Asio timer.");
        co_await ui.delay(300ms);
        co_await ui.fade(true);
        co_await ui.dialogue("Finished. Press a key to close the example.");
    }
    std::cout << "Coroutine flow returned " << choice << '\n';
}

struct Demo
{
    Game game;
    GuiSession ui{game};
};

template<class Operation> SDL_AppResult checked(Operation operation)
{
    try { return operation(); }
    catch (const GuiExit&) { return SDL_APP_SUCCESS; }
    catch (const std::exception& error)
    {
        std::cerr << error.what() << '\n';
        return SDL_APP_FAILURE;
    }
}

SDL_AppResult SDL_AppInit(void** appstate, int argc, char** argv)
{
    return checked([&] {
        auto* demo = new Demo{Game(argc > 1 ? argv[1] : ".")};
        *appstate = demo;
        demo->ui.initialize();
        demo->ui.startFlow(shopFlow(demo->ui));
        return SDL_APP_CONTINUE;
    });
}

SDL_AppResult SDL_AppEvent(void* appstate, SDL_Event* event)
{
    static_cast<Demo*>(appstate)->ui.enqueueEvent(*event);
    return SDL_APP_CONTINUE;
}

SDL_AppResult SDL_AppIterate(void* appstate)
{
    return checked([&] {
        return static_cast<Demo*>(appstate)->ui.iterate() ? SDL_APP_CONTINUE : SDL_APP_SUCCESS;
    });
}

void SDL_AppQuit(void* appstate, SDL_AppResult)
{
    delete static_cast<Demo*>(appstate);
}
