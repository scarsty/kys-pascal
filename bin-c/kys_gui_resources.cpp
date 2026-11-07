#include "kys_gui_resources.h"
#include <stdexcept>
#include <utility>

namespace kysppc
{
GuiRenderer::Data::Data() : surfaces_(std::make_unique<SurfaceResources>(presenter))
{
    presenter.bindTarget(surfaces_->screen, screenTexture);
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
    surfaces_ = std::make_unique<SurfaceResources>(presenter);
    presenter.bindTarget(surfaces_->screen, screenTexture);
}

GuiRenderer::Data::~Data()
{
    presenter.shutdown();
}

void GuiRenderer::clearBattlePortraits() { gui->bHead.clear(); }
SurfaceDeleter GuiRenderer::surfaceDeleter() { return {&gui->presenter}; }
const SurfaceResources& GuiRenderer::surfaces() const { return gui->surfaces(); }
SurfacePtr GuiRenderer::temporarySurface(SDL_Surface* surface) { return {surface, surfaceDeleter()}; }
bool GuiRenderer::blit(SDL_Surface* from, const SDL_Rect* source, SDL_Surface* to, SDL_Rect* destination)
{ return gui->presenter.blit(from, source, to, destination); }
void GuiRenderer::startTextInput(const SDL_Rect& area) { SDL_StartTextInput(gui->window); SDL_SetTextInputArea(gui->window, &area, 0); }
void GuiRenderer::stopTextInput() { SDL_StopTextInput(gui->window); }

SdlSubsystems::~SdlSubsystems()
{
    if (fonts) TTF_Quit();
    if (video) SDL_QuitSubSystem(SDL_INIT_VIDEO);
}
} // namespace kysppc
