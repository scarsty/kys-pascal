#include "kys_gui_resources.h"
#include "kys_gui_platform.h"
#include <stdexcept>
#include <utility>

namespace kysppc
{
GuiResources::GuiResources() : presenter(*this), surfaces_(std::make_unique<SurfaceResources>(presenter)) {}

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

bool GuiResources::initializeAudio()
{
    if (!subsystems_.audio) subsystems_.audio = MIX_Init();
    return subsystems_.audio;
}

void GuiResources::watchEvents(void* context)
{
    if (eventContext_) SDL_RemoveEventWatch(eventFilter, eventContext_);
    eventContext_ = nullptr;
    if (!SDL_AddEventWatch(eventFilter, context)) throw std::runtime_error(SDL_GetError());
    eventContext_ = context;
}

void AudioSystem::reset()
{
    AudioSystem replacement;
    replacement.music.resize(music.size());
    replacement.eSound.resize(eSound.size());
    replacement.aSound.resize(aSound.size());
    mixer.reset(); // Destroys all tracks before their borrowed audio.
    *this = std::move(replacement);
}

void GuiResources::releaseAudio()
{
    audio.reset();
    pendingTrack = -1;
}

void GuiResources::releaseSurfaces()
{
    presenter.shutdown();
    bHead.clear(); // Portraits borrow surfaces in the cache.
    surfaces_ = std::make_unique<SurfaceResources>(presenter);
}

GuiResources::~GuiResources()
{
    if (eventContext_) SDL_RemoveEventWatch(eventFilter, eventContext_);
    presenter.shutdown();
}

SdlSubsystems::~SdlSubsystems()
{
    if (audio) MIX_Quit();
    if (fonts) TTF_Quit();
    if (video) SDL_QuitSubSystem(SDL_INIT_VIDEO);
}
} // namespace kysppc
