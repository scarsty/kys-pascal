#include "kys_gui_resources.h"
#include "kys_gui_platform.h"
#include <stdexcept>
#include <utility>

namespace kysppc
{
GuiResources::GuiResources() : surfaces_(std::make_unique<SurfaceResources>(presenter))
{
    presenter.bindTarget(surfaces_->screen, screenTexture);
}

void GuiResources::initializeVideo()
{
    if (subsystems_.video) return;
    if (!SDL_Init(SDL_INIT_VIDEO)) throw std::runtime_error(SDL_GetError());
    subsystems_.video = true;
}

void GuiResources::initializeFonts()
{
    if (subsystems_.fonts) return;
    if (!TTF_Init()) throw std::runtime_error(SDL_GetError());
    subsystems_.fonts = true;
}

void GuiResources::watchEvents(void* context)
{
    if (eventContext_) SDL_RemoveEventWatch(eventFilter, eventContext_);
    eventContext_ = nullptr;
    if (!SDL_AddEventWatch(eventFilter, context)) throw std::runtime_error(SDL_GetError());
    eventContext_ = context;
}

void GuiResources::releaseSurfaces()
{
    presenter.shutdown();
    bHead.clear(); // Portraits borrow surfaces in the cache.
    surfaces_ = std::make_unique<SurfaceResources>(presenter);
    presenter.bindTarget(surfaces_->screen, screenTexture);
}

GuiResources::~GuiResources()
{
    if (eventContext_) SDL_RemoveEventWatch(eventFilter, eventContext_);
    presenter.shutdown();
}

SdlSubsystems::~SdlSubsystems()
{
    if (fonts) TTF_Quit();
    if (video) SDL_QuitSubSystem(SDL_INIT_VIDEO);
}
} // namespace kysppc
