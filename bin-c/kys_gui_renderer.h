#pragma once
#include "kys_records.h"
#include "kys_presentation_events.h"
#include "kys_presenter.h"
#include "kys_audio.h"
#include "kys_gui_preferences.h"
#include "kys_view.h"
#include "kys_text.h"
#include "kys_assets.h"
#include "kys_battle_gui.h"
#include <span>
namespace kysppc
{
struct SurfaceResources;
struct GuiAnimationState
{
    int mainMapStep = 0, mainMapStill = 0, mainMapStillCount = 0;
    bool sceneIdle = false;
    unsigned ambientFrame = 0;
};
class GuiRenderer
{
public:
    GuiRenderer(GameView view, GuiAnimationState& animation, GuiPreferences& preferences, AudioPlayer& audio);
    ~GuiRenderer();
    SceneImage sceneImage() const;
    void drawTitlePic(int num, int px, int py);
    void drawMPic(int num, int px, int py);
    void drawMPic(int num, int px, int py, int shadow, int alpha, uint32_t mixColor, int mixAlpha);
    void drawMPic(int num, int px, int py, int shadow, int alpha, uint32_t mixColor, int mixAlpha, int totalpix);
    void drawSPic(int num, int px, int py, int xx, int yy, int xw, int yh);
    void drawSPic(int num, int px, int py, int xx, int yy, int xw, int yh, int shadow, int alpha);
    void drawSPic(int num, int px, int py, int xx, int yy, int xw, int yh, int shadow, int alpha, uint32_t mixColor, int mixAlpha);
    void drawSPic(int num, int px, int py, int shadow, int alpha, int depth, uint32_t mixColor, int mixAlpha);
    void initialSPic(int num, int px, int py, SDL_Surface* img, int widthI, int heightI, char* blockW, int widthW, int heightW, int depth, uint32_t mixColor = 0, int mixAlpha = 0);
    void initialSPic(int num, int px, int py, int areaX, int areaY, int areaW, int areaH, int needBlock = 0, int depth = 0, int temp = 0);
    void drawHeadPic(int num, int px, int py);
    void drawHeadPic(int num, int px, int py, SDL_Surface* scr);
    void drawHeadPic(int num, int px, int py, int shadow, int alpha, int depth, uint32_t mixColor, int mixAlpha);
    void drawIPic(int num, int px, int py);
    void drawIPic(int num, int px, int py, int shadow, int alpha, uint32_t mixColor, int mixAlpha);
    void drawBPic(int num, int px, int py, int shadow);
    void drawBPic(int num, int px, int py, int shadow, int alpha);
    void drawBPic(int num, int px, int py, int shadow, int alpha, uint32_t mixColor, int mixAlpha);
    void drawBPic(int num, int px, int py, int shadow, int alpha, int depth, uint32_t mixColor, int mixAlpha);
    void initialBPic(int num, int px, int py, SDL_Surface* img, int widthI, int heightI, char* blockW, int widthW, int heightW, int depth, uint32_t mixColor = 0, int mixAlpha = 0);
    void drawEPic(int num, int px, int py);
    void drawEPic(int num, int px, int py, int shadow, int alpha, int depth, uint32_t mixColor, int mixAlpha);
    void drawFPic(int headnum, int num, int px, int py, int shadow, int alpha);
    void drawFPic(int headnum, int num, int px, int py, int shadow, int alpha, uint32_t mixColor, int mixAlpha);
    void drawFPic(int headnum, int num, int px, int py, int shadow, int alpha, int depth, uint32_t mixColor, int mixAlpha);
    void drawCPic(int num, int px, int py, int shadow, int alpha);
    void drawCPic(int num, int px, int py, int shadow, int alpha, uint32_t mixColor, int mixAlpha);
    void redraw();
    void recordFreshScreen(int x = 0, int y = 0, int w = 0, int h = 0);
    void loadFreshScreen(int x = 0, int y = 0, int w = 0, int h = 0);
    void drawMMap();
    void drawScene();
    void drawScene(const SceneImage& image);
    void drawSceneWithoutRole();
    void drawSceneWithoutRole(int cx, int cy);
    void drawRoleOnScene();
    void drawRoleOnScene(int cx, int cy);
    void drawRoleOnScene(const SceneImage& image, int cx, int cy);
    void initialScene();
    void initialScene(int onlyvisible);
    void initialScene(const SceneImage& image, int onlyvisible);
    void expandGroundOnImg(SDL_Surface* img, int imgW, int imgH);
    void expandGroundOnImg(SDL_Surface* img, int imgW, int imgH, const int16_t (&ground)[64][64], bool sceneMode);
    void loadScenePart(int cx, int cy);
    TPosition calPosOnImage(int x, int y);
    TPosition calLtPosOnImageByCenter(int cx, int cy);
    void drawBField(int needProgress = 1);
    void drawBfieldWithoutRole();
    void drawRoleOnBfield(int x, int y, uint32_t mixColor = 0, int mixAlpha = 0, int alpha_ = 75);
    void drawBattleActorImage(const BattleActorImage& image, int x, int y, int cameraX, int cameraY,
    int face, uint32_t mixColor = 0, int mixAlpha = 0, int alpha = 75);
    void initialBFieldImage();
    void initialBFieldImage(const BattleMapImage& map);
    void initialBFieldPosition(const BattleMapImage& map, int x, int y);
    void loadBfieldPart(int cx, int cy, int noBuild = 0);
    void loadBFieldPart2(int x, int y, int alpha);
    void drawBattleCursor(const GuiBattleAim& request, int aimX, int aimY);
    void drawClouds();
    void drawProgress();
    void drawProgress(std::span<const TBattleRole> actors);
    void drawProgress(std::span<const TBattleRole> actors, bool progressMode);
    void drawVirtualKey();
    void initialSceneOnePosition(int x, int y, int x1, int y1, int w, int h, int depth, int temp);
    void initialSceneOnePosition(const SceneImage& image, int x, int y, int x1, int y1, int w, int h, int depth, int temp);
    void readTiles();
    void ensureMapTiles(MapTiles tiles);
    void ensurePortraits();
    void ensureEffects();
    void initialFonts();
    void putPixel(SDL_Surface* surface, int x, int y, uint32_t pixel);
    void displayImage(const char* fileName, int x, int y);
    uint32_t colColor(uint8_t num);
    void drawRectangle(SDL_Surface* sur, int x, int y, int w, int h,
    int colorin, uint32_t colorframe, int alpha);
    void drawRectangleWithoutFrame(SDL_Surface* sur, int x, int y, int w, int h,
    uint32_t colorin, int alpha);
    bool judgeInScreen(int px, int py, int w, int h, int xs, int ys);
    bool judgeInScreen(int px, int py, int w, int h, int xs, int ys,
    int xx, int yy, int xw, int yh);
    void drawRle8Pic(const char* colorPanel, int num, int px, int py,
    const int* pictureOffsets, const uint8_t* pictureBytes,
    const char* rectArea, SDL_Surface* Image,
    int widthI, int heightI, int sizeI, int shadow);
    void drawRle8Pic(const char* colorPanel, int num, int px, int py,
    const int* pictureOffsets, const uint8_t* pictureBytes,
    const char* rectArea, SDL_Surface* Image,
    int widthI, int heightI, int sizeI,
    int shadow, int alpha);
    void drawRle8Pic(const char* colorPanel, int num, int px, int py,
    const int* pictureOffsets, const uint8_t* pictureBytes,
    const char* rectArea, SDL_Surface* Image,
    int widthI, int heightI, int sizeI,
    int shadow, int alpha,
    char* blockImageW, const char* blockPosition,
    int widthW, int heightW, int sizeW,
    int depth, uint32_t mixColor, int mixAlpha,
    int totalpix = 0);
    TPosition getPositionOnScreen(int x, int y, int centerX, int centerY);
    void drawText(const std::string& word, int xPos, int yPos, uint32_t color);
    void drawEngText(const std::string& word, int xPos, int yPos, uint32_t color);
    void drawShadowText(const std::string& word, int xPos, int yPos, uint32_t color1, uint32_t color2);
    void drawEngShadowText(const std::string& word, int xPos, int yPos, uint32_t color1, uint32_t color2);
    void drawBig5Text(const char* str, int xPos, int yPos, uint32_t color);
    void drawBig5ShadowText(const char* word, int xPos, int yPos, uint32_t color1, uint32_t color2);
    void drawTextWithRect(const std::string& word, int x, int y, int w, uint32_t color1, uint32_t color2);
    void drawTextWithRectNoUpdate(const std::string& word, int x, int y, int w, uint32_t color1, uint32_t color2);
    void updateScreen(SDL_Surface* source, int x, int y, int w, int h);
    void resizeWindow(int w, int h);
    void switchFullscreen();
    void updateAllScreen();
    void applyRenderScale();
    void transBlackScreen();
    int screenWidth();
    int screenHeight();
    void initializeWindow();
    void loadVirtualKeys();
    void loadInterfaceAssets();
    void prepareBattleMap(const BattleSceneImage& scene);
    void prepareBattleAssets(const BattleStartedEvent& started);
    void cloudCreate(int num);
    void cloudCreateOnSide(int num);
    void advanceClouds();
    void changeCol();
    void tic();
    void toc();
    void writePalette(const PaletteWriteEvent& cue);
    const SurfaceResources& surfaces() const;
    void clearBattlePortraits();
    SurfaceDeleter surfaceDeleter();
    SurfacePtr temporarySurface(SDL_Surface* surface);
    bool blit(SDL_Surface* from, const SDL_Rect* source, SDL_Surface* to, SDL_Rect* destination);
    void startTextInput(const SDL_Rect& area);
    void stopTextInput();
private:
    GuiPreferences& preferences;
    AudioPlayer& audio;
    GameView view;
    GuiAnimationState& animation;
    ChineseConversion conversion;
    struct Data;
    std::unique_ptr<Data> gui;
    friend class WorldMapOverview;
    friend struct GameFixtureAccess;
    TTF_Font* chineseGlyphFont(uint32_t codepoint);
};
}
