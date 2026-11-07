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
class SurfaceHandle
{
    SurfacePtr value_;
public:
    explicit SurfaceHandle(Presenter& presenter) : value_(nullptr, SurfaceDeleter{&presenter}) {}
    SurfaceHandle(SurfaceHandle&&) = default;
    SurfaceHandle& operator=(SurfaceHandle&&) = default;
    SurfaceHandle& operator=(SDL_Surface* p) { if (p != value_.get()) value_.reset(p); return *this; }
    SDL_Surface* get() const { return value_.get(); }
    operator SDL_Surface*() const { return get(); }
    SDL_Surface* operator->() const { return get(); }
};

class SpriteCache
{
    Presenter& presenter_;
    std::vector<SurfaceHandle> images_;
public:
    explicit SpriteCache(Presenter& presenter) : presenter_(presenter) {}
    void resize(size_t n)
    {
        while (images_.size() < n) images_.emplace_back(presenter_);
        if (n < images_.size()) images_.erase(images_.begin() + n, images_.end());
    }
    void push_back(SDL_Surface* image)
    {
        SurfacePtr incoming(image, SurfaceDeleter{&presenter_});
        images_.emplace_back(presenter_);
        images_.back() = incoming.release();
    }
    size_t size() const { return images_.size(); }
    bool empty() const { return images_.empty(); }
    SurfaceHandle& operator[](size_t i) { return images_[i]; }
    SDL_Surface* operator[](size_t i) const { return images_[i].get(); }
};

class GlyphCache
{
    Presenter& presenter_;
    std::map<int, SurfaceHandle> images_;
public:
    explicit GlyphCache(Presenter& presenter) : presenter_(presenter) {}
    SDL_Surface* get(int key) const { auto it = images_.find(key); return it == images_.end() ? nullptr : it->second.get(); }
    void set(int key, SDL_Surface* image)
    {
        SurfacePtr incoming(image, SurfaceDeleter{&presenter_});
        images_.try_emplace(key, presenter_).first->second = incoming.release();
    }
    bool empty() const { return images_.empty(); }
};

struct SurfaceResources
{
    explicit SurfaceResources(Presenter& p) : titleLabels(p), screen(p), freshScreen(p), imgScene(p), imgSceneBack(p),
        imgBField(p), imgBBuild(p), mSurface(p), sSurface(p), cachedImage(p), virtualKeyU(p), virtualKeyD(p),
        virtualKeyL(p), virtualKeyR(p), virtualKeyA(p), virtualKeyB(p), headSurface(p), itemSurface(p), glyphSurfaces(p) {}
    SurfaceHandle titleLabels, screen, freshScreen, imgScene, imgSceneBack, imgBField, imgBBuild, mSurface, sSurface,
        cachedImage, virtualKeyU, virtualKeyD, virtualKeyL, virtualKeyR, virtualKeyA, virtualKeyB;
    SpriteCache headSurface, itemSurface;
    GlyphCache glyphSurfaces;
    std::string cachedImageName;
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
    TextureHandle screenTexture;
    FontHandle chineseFont, englishFont;
#ifdef __EMSCRIPTEN__
    FontHandle fullChineseFont;
#endif
    std::shared_ptr<const BattleMapImage> displayedBattleMap;

    uint8_t aCol[769] = { };
    uint8_t aCol1[769] = { };
    uint8_t aCol2[769] = { };

    std::vector<int16_t> blockImg;    // 场景和战场的遮挡信息
    std::vector<int16_t> blockImg2;
    TPosition blockScreen;

    int mPicAmount = 0, sPicAmount = 0, bPicAmount = 0;
    int ePicAmount = 0, cPicAmount = 0, fPicAmount = 0, hPicAmount = 0;

    std::vector<uint8_t> mPic, sPic, wPic, ePic, hPic, cPic, titlePic;
    std::vector<int> mIdx, sIdx, wIdx, eIdx, hIdx, cIdx, titleIdx;

    std::vector<uint8_t> fPic[1000];
    std::vector<int> fIdx[1000];

    std::vector<SDL_Surface*> bHead; // Borrows from surfaces().headSurface.

    std::vector<TCloud> cloud;

    uint32 changeColorList[2][21] = { };    // 替换色表, 无用

    int16_t extendedGround[64][64]{};    // 用来使场景边缘的显示效果改善
    int imageWidth = 0, imageHeight = 0;

    uint64_t timerStart = 0;
};

constexpr uint32 rMask = 0xFF0000;
constexpr uint32 gMask = 0xFF00;
constexpr uint32 bMask = 0xFF;
constexpr uint32 aMask = 0xFF000000;
} // namespace kysppc
