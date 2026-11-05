#pragma once
#include "kys_records.h"
#include "kys_presentation_events.h"
#include "kys_presenter.h"
#include <SDL3/SDL.h>
#include <SDL3_mixer/SDL_mixer.h>
#include <SDL3_ttf/SDL_ttf.h>
#include <map>
#include <string>
#include <vector>

namespace kysppc
{
// Assigning a raw pointer transfers ownership; conversions and get() only borrow it.
template<class T, auto Destroy>
class ResourceHandle
{
    struct Deleter { void operator()(T* p) const { if (p) Destroy(p); } };
    std::unique_ptr<T, Deleter> value_;
public:
    ResourceHandle() = default;
    ResourceHandle(ResourceHandle&&) = default;
    ResourceHandle& operator=(ResourceHandle&&) = default;
    ResourceHandle& operator=(T* p) { if (p != value_.get()) value_.reset(p); return *this; }
    T* get() const { return value_.get(); }
    operator T*() const { return get(); }
    T* operator->() const { return get(); }
    void reset() { value_.reset(); }
};
using FontHandle = ResourceHandle<TTF_Font, TTF_CloseFont>;
using TextureHandle = ResourceHandle<SDL_Texture, SDL_DestroyTexture>;
using WindowHandle = ResourceHandle<SDL_Window, SDL_DestroyWindow>;
using RendererHandle = ResourceHandle<SDL_Renderer, SDL_DestroyRenderer>;
using MutexHandle = ResourceHandle<SDL_Mutex, SDL_DestroyMutex>;
using AudioHandle = ResourceHandle<MIX_Audio, MIX_DestroyAudio>;
using MixerHandle = ResourceHandle<MIX_Mixer, MIX_DestroyMixer>;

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

struct AudioSystem
{
    // Mixer destruction invalidates its tracks before the audio objects are freed.
    std::vector<AudioHandle> music, eSound, aSound;
    AudioHandle fileMusic;
    MixerHandle mixer;
    MIX_Track* musicTrack = nullptr;
    MIX_Track* sfxTracks[10] = {};
    int sfxNextTrack = 0;
    void reset();
};

struct SdlSubsystems
{
    bool video = false, fonts = false, audio = false;
    ~SdlSubsystems();
};

// One frontend session owns its settings, caches and native resources.
// Never copied: every SDL handle has exactly one teardown owner.
class GuiResources
{
public:
    GuiResources();
    ~GuiResources();
    GuiResources(const GuiResources&) = delete;
    GuiResources& operator=(const GuiResources&) = delete;
    void initializeVideo();
    void initializeFonts();
    bool initializeAudio();
    void watchEvents(void* context);
    void releaseSurfaces();
    void releaseAudio();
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
    AudioSystem audio;
    WindowHandle window;
    RendererHandle renderer;
    TextureHandle screenTexture;
    FontHandle chineseFont, englishFont;
#ifdef __EMSCRIPTEN__
    FontHandle fullChineseFont;
#endif
    MutexHandle mutex;
    int pendingTrack = -1, pendingTimes = -1, pendingFromBeginning = 1;
    bool sortInventoryById = false;
    int previousBattleMusic = -1;
    std::shared_ptr<const BattleMapImage> displayedBattleMap;
private:
    void* eventContext_ = nullptr;
public:
    std::string title = "All Heros in Kam Yung's Stories";
    std::string version = "";

    const char* chineseFontPath = "resource/chinese.ttf";
    int chineseFontSize = 20;
    const char* englishFontPath = "resource/eng.ttf";
    int englishFontSize = 19;
    int chineseFontSpaceWidth = 10;

    int centerX = 400;
    int centerY = 225;

    uint8_t aCol[769] = { };
    uint8_t aCol1[769] = { };
    uint8_t aCol2[769] = { };

    int bigPngTile = 0;
    int fullscreen = 0;    // 是否全屏
    int resolutionX = 1280;
    int resolutionY = 720;
    int simple = 1;       // 是否简体
    int smooth = 1;       // 平滑设置: 0-完全不平滑, 1-仅标准分辨率不平滑, 2-任何时候都使用平滑
    int wmp4Pic = 0;    // 战场人物的静止贴图使用WMP中的图片，否则直接从fight中计算

    SDL_Event event = { };
    bool battleAutoEscapePressed = false;    // 自动战斗中ESC被按下的标志（防止事件被后续事件覆盖）

    uint32 screenFlag = 0;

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

    int volume = 30, soundVolume = 30, sound3D = 1;    // 音乐音量, 音效音量, 是否启用3D音效
    int startMusic = 16;
    int nowMusic = -1;            // 正在播放的音乐

    int sceneAnimationMode = 2;            // 场景内动态效果处理方式: 0-关闭, 1-打开, 2-用另一线程处理

    int cloudAmount = 60;    // 云的数量
    std::vector<TCloud> cloud;

    int walkSpeed = 10, walkSpeed2 = 10, battleSpeed = 10;    // 行走时的主延时, 如果觉得行走速度慢可以修改这里
    int worldAnimationEnabled = 1;                                             // 主地图动态效果
    int showSubsceneName = 0;                                  // 主地图是否显示当前子场景名称
    int showBattleHp = 1;                                      // 战斗时是否显示头顶血条
    int nightEffect = 0;                                        // 是否使用白昼和黑夜效果
    int exitGame = 1;                                           // 退出时的提问方式
    int expandGround = 1;

    TPosition titlePosition = { };
    TPosition openPicPosition = { -1, -1 };

    uint32 changeColorList[2][21] = { };    // 替换色表, 无用
    bool askingQuit = false;                // 是否正在提问退出
    int beginTime = 0;                      // 游戏开始时间, 单位为分钟, 0~1439
    double nowTime = 0;
    bool loadingScene = false;    // 是否正在载入场景

    int destinationEvent = -1;
    int saveNum = 0;                                  // 存档号, 未使用

    int16_t extendedGround[64][64]{};    // 用来使场景边缘的显示效果改善
    int imageWidth = 0, imageHeight = 0;

    uint32 joyReturn = 0, joyEscape = 0;
    uint32 joyLeft = 0, joyRight = 0, joyUp = 0, joyDown = 0;
    uint32 joyMouseLeft = 0, joyAxisDelay = 0;

    int cellPhone = 0;
    int screenRotate = 0;
    int fingerCount = 0;      // 双指操作计数
    uint32 fingerTick = 0;    // 双指操作间隔
    bool freeWalking = false;
    bool battleSelecting = false;    // 是否处于战场上选择

    int showVirtualKey = 0;
    uint32 virtualKeyValue = 0;
    int virtualCrossX = 150, virtualCrossY = 250;
    int virtualKeySize = 60;
    int virtualAx = 0, virtualAy = 0;
    int virtualBx = 0, virtualBy = 0;

    int rendererDriverIndex = 0;
    int touchWalk = 1;
    int skipTalk = 0;

    uint64_t timerStart = 0;
};

constexpr uint32 rMask = 0xFF0000;
constexpr uint32 gMask = 0xFF00;
constexpr uint32 bMask = 0xFF;
constexpr uint32 aMask = 0xFF000000;
} // namespace kysppc
