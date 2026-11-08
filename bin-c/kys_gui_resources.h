#pragma once
#include "kys_records.h"
#include "kys_gui_renderer.h"
#include "kys_presentation_events.h"
#include "kys_presenter.h"
#include <SDL3/SDL.h>
#include "kys_audio.h"
#include "kys_resource_handle.h"
#include <SDL3_ttf/SDL_ttf.h>
#include <map>
#include <string>
#include <vector>

namespace kysppc
{
class SpriteCache
{
    std::vector<SurfaceHandle> images_;
public:
    SpriteCache() = default;
    void resize(size_t n)
    {
        while (images_.size() < n)
        {
            images_.emplace_back();
        }
        if (n < images_.size()) images_.erase(images_.begin() + n, images_.end());
    }
    void push_back(SDL_Surface* image)
    {
        SurfacePtr incoming(image, SurfaceDeleter{ });
        images_.emplace_back();
        images_.back() = incoming.release();
    }
    size_t size() const { return images_.size(); }
    bool empty() const { return images_.empty(); }
    SurfaceHandle& operator[](size_t i) { return images_[i]; }
    SDL_Surface* operator[](size_t i) const { return images_[i].get(); }
};

struct SurfaceResources
{
    SurfaceHandle titleLabels, screen, mapGround, mapBuildings, overview, virtualKeyU, virtualKeyD, virtualKeyL, virtualKeyR, virtualKeyA, virtualKeyB;
    SpriteCache headSurface, itemSurface;
    std::map<std::string, SurfaceHandle> images;
};

struct SdlSubsystems
{
    bool video = false, fonts = false;
    ~SdlSubsystems();
};

// Private renderer storage owns its caches and native resources.
// Never copied: every SDL handle has exactly one teardown owner.
struct GuiRenderer::Data
{
public:
    Data();
    ~Data();
    Data(const Data&) = delete;
    Data& operator=(const Data&) = delete;
    void initializeVideo();
    void initializeFonts();
    void releaseSurfaces();
private:
    // Declaration order keeps SDL and the presenter alive until their dependants die.
    SdlSubsystems subsystems_;
public:
    Presenter presenter;
private:
    std::unique_ptr<SurfaceResources> surfaces_;
public:
    SurfaceResources& surfaces() { return *surfaces_; }
    const SurfaceResources& surfaces() const { return *surfaces_; }
    MutexHandle mutex;
    WindowHandle window;
    RendererHandle renderer;
    FontHandle chineseFont, englishFont;
#ifdef __EMSCRIPTEN__
    FontHandle fullChineseFont;
#endif
    int displayedBattleMap = -1;
    int activeScene = -1;
    bool mapDirty = true;
    bool sceneAnimationDirty = false;
    bool battleSnapshotPrepared = false;

    uint8_t aCol[769] = { };
    uint8_t aCol1[769] = { };
    uint8_t aCol2[769] = { };

    std::vector<int16_t> blockImg;    // 场景和战场的遮挡信息
    TPosition blockScreen;

    int mPicAmount = 0, sPicAmount = 0, bPicAmount = 0;
    int ePicAmount = 0, cPicAmount = 0, hPicAmount = 0;

    ResourceHandle<SDL_Palette, SDL_DestroyPalette> palette;
    SpriteGroup mSprites, sSprites, wSprites, eSprites, hSprites, cSprites, titleSprites;
    SpriteGroup fSprites[1000];

    std::vector<SDL_Surface*> bHead; // Borrows from surfaces().headSurface.

    std::vector<TCloud> cloud;


    int16_t extendedGround[64][64]{};    // 用来使场景边缘的显示效果改善
    int imageWidth = 0, imageHeight = 0;

    uint64_t timerStart = 0;
};

constexpr uint32 rMask = 0xFF0000;
constexpr uint32 gMask = 0xFF00;
constexpr uint32 bMask = 0xFF;
constexpr uint32 aMask = 0xFF000000;
} // namespace kysppc
