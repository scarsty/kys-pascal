#include "kys_main.h"
#include "kys_gui_context.h"
#include <cstdio>
#include <exception>

#define SDL_MAIN_USE_CALLBACKS 1
#include <SDL3/SDL_main.h>

namespace
{
struct Application
{
    kysppc::Game game;
    kysppc::GuiSession ui{game};
};

template<class Operation> SDL_AppResult checked(Operation operation)
{
    try { return operation(); }
    catch (const kysppc::GuiExit&) { return SDL_APP_SUCCESS; }
    catch (const std::exception& error)
    {
        std::fprintf(stderr, "Game startup or execution failed: %s\n", error.what());
    }
    catch (...)
    {
        std::fprintf(stderr, "Game startup or execution failed with an unknown exception\n");
    }
    return SDL_APP_FAILURE;
}
}

SDL_AppResult SDL_AppInit(void** appstate, int argc, char**)
{
    return checked([&] {
        bool phoneMode = argc == 2;
        auto* app = new Application{kysppc::createGame(phoneMode)};
        *appstate = app;
        app->ui.start(phoneMode);
        return SDL_APP_CONTINUE;
    });
}

SDL_AppResult SDL_AppEvent(void* appstate, SDL_Event* event)
{
    static_cast<Application*>(appstate)->ui.enqueueEvent(*event);
    return SDL_APP_CONTINUE;
}

SDL_AppResult SDL_AppIterate(void* appstate)
{
    return checked([&] {
        return static_cast<Application*>(appstate)->ui.iterate() ? SDL_APP_CONTINUE : SDL_APP_SUCCESS;
    });
}

void SDL_AppQuit(void* appstate, SDL_AppResult)
{
    delete static_cast<Application*>(appstate);
}
