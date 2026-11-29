#include "kys_gui_resources.h"

#include <stdexcept>

namespace kysppc
{

GuiRenderer::Data::Data() : surfaces_(std::make_unique<SurfaceResources>())
{
    presenter.bindTarget(surfaces_->screen);
}

void GuiRenderer::Data::initializeVideo()
{
    if (subsystems_.video) return;
    if (!SDL_Init(SDL_INIT_VIDEO)) throw std::runtime_error(SDL_GetError());
    subsystems_.video = true;
}

void GuiRenderer::Data::initializeFonts()
{
    if (subsystems_.fonts) return;
    if (!TTF_Init()) throw std::runtime_error(SDL_GetError());
    subsystems_.fonts = true;
}

void GuiRenderer::Data::releaseSurfaces()
{
    presenter.shutdown();
    bHead.clear(); // Portraits borrow surfaces in the cache.
    surfaces_ = std::make_unique<SurfaceResources>();
    presenter.bindTarget(surfaces_->screen);
}

GuiRenderer::Data::~Data()
{
    presenter.shutdown();
}

SdlSubsystems::~SdlSubsystems()
{
    if (fonts) TTF_Quit();
    if (video) SDL_QuitSubSystem(SDL_INIT_VIDEO);
}

} // namespace kysppc
