#include "kys_gui_resources.h"
#include "kys_engine.h"
#include <algorithm>
#include <iterator>
#include <stdexcept>
#include <utility>

namespace kysppc
{
GuiResources::GuiResources() : presenter(*this) {}

void GuiResources::initializeVideo()
{
    if (videoInitialized_) return;
    if (!SDL_Init(SDL_INIT_VIDEO)) throw std::runtime_error(SDL_GetError());
    videoInitialized_ = true;
}

void GuiResources::initializeFonts()
{
    if (fontsInitialized_) return;
    if (!TTF_Init()) throw std::runtime_error(SDL_GetError());
    fontsInitialized_ = true;
}

bool GuiResources::initializeAudio()
{
    if (!audioInitialized_) audioInitialized_ = MIX_Init();
    return audioInitialized_;
}

void GuiResources::watchEvents(void* context)
{
    if (eventContext_) SDL_RemoveEventWatch(eventFilter, eventContext_);
    eventContext_ = nullptr;
    if (!SDL_AddEventWatch(eventFilter, context)) throw std::runtime_error(SDL_GetError());
    eventContext_ = context;
}

void GuiResources::releaseAudio()
{
    // Destroy the tracks with their mixer before freeing the audio they borrow.
    if (mixer) MIX_DestroyMixer(std::exchange(mixer, nullptr));
    musicTrack = nullptr;
    std::fill(std::begin(sfxTracks), std::end(sfxTracks), nullptr);
    sfxNextTrack = 0;
    for (auto* collection : {&music, &eSound, &aSound})
    {
        for (auto*& audio : *collection)
            if (audio) MIX_DestroyAudio(std::exchange(audio, nullptr));
    }
    if (fileMusic) MIX_DestroyAudio(std::exchange(fileMusic, nullptr));
    pendingTrack = -1;
}

void GuiResources::releaseSurfaces()
{
    presenter.shutdown();
    for (auto& [key, surface] : glyphSurfaces) presenter.destroy(surface);
    glyphSurfaces.clear();
    // Battle portraits borrow the persistent portrait cache.
    bHead.clear();
    auto release = [&](auto& surfaces) {
        for (auto* surface : surfaces) presenter.destroy(surface);
        surfaces.clear();
    };
    for (auto* collection : {&worldPngTiles, &scenePngTiles, &battlePngTiles, &effectPngTiles,
             &cloudPngTiles, &titlePngTiles, &headSurface, &itemSurface}) release(*collection);
    for (auto& tiles : fightPngTiles) release(tiles);
    for (auto** surface : {&screen, &freshScreen, &imgScene, &imgSceneBack,
             &imgBField, &imgBBuild, &mSurface, &sSurface, &cachedImage,
             &titleLabels, &virtualKeyU, &virtualKeyD, &virtualKeyL,
             &virtualKeyR, &virtualKeyA, &virtualKeyB})
    {
        presenter.destroy(std::exchange(*surface, nullptr));
    }
    cachedImageName.clear();
}

GuiResources::~GuiResources()
{
    if (eventContext_) SDL_RemoveEventWatch(eventFilter, eventContext_);
    releaseAudio();
    releaseSurfaces();
#ifdef __EMSCRIPTEN__
    if (fullChineseFont) TTF_CloseFont(fullChineseFont);
#endif
    if (chineseFont) TTF_CloseFont(chineseFont);
    if (englishFont) TTF_CloseFont(englishFont);
    SDL_DestroyTexture(screenTexture);
    SDL_DestroyRenderer(renderer);
    SDL_DestroyWindow(window);
    SDL_DestroyMutex(mutex);
    if (audioInitialized_) MIX_Quit();
    if (fontsInitialized_) TTF_Quit();
    if (videoInitialized_) SDL_QuitSubSystem(SDL_INIT_VIDEO);
}
} // namespace kysppc
