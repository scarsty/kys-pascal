#pragma once
#include "kys_assets.h"
#include "kys_audio.h"
#include "kys_battle_gui.h"
#include "kys_gui_display.h"
#include "kys_gui_preferences.h"
#include "kys_presentation_events.h"
#include "kys_presenter.h"
#include "kys_records.h"
#include "kys_text.h"
#include "kys_view.h"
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
    GuiRenderer(GameView view, GuiDisplayState& display, GuiAnimationState& animation, GuiPreferences& preferences, AudioPlayer& audio);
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
    void initialSPic(int num, int px, int py, SDL_Surface* img, char* blockW, int depth, uint32_t mixColor = 0, int mixAlpha = 0);
    void initialSPic(int num, int px, int py, int areaX, int areaY, int areaW, int areaH, int needBlock = 0, int depth = 0);
    void drawHeadPic(int num, int px, int py);
    void drawHeadPic(int num, int px, int py, SDL_Surface* scr);
    void drawHeadPic(int num, int px, int py, int shadow, int alpha, int depth, uint32_t mixColor, int mixAlpha);
    void drawIPic(int num, int px, int py);
    void drawIPic(int num, int px, int py, int shadow, int alpha, uint32_t mixColor, int mixAlpha);
    void drawBPic(int num, int px, int py, int shadow);
    void drawBPic(int num, int px, int py, int shadow, int alpha);
    void drawBPic(int num, int px, int py, int shadow, int alpha, uint32_t mixColor, int mixAlpha);
    void drawBPic(int num, int px, int py, int shadow, int alpha, int depth, uint32_t mixColor, int mixAlpha);
    void initialBPic(int num, int px, int py, SDL_Surface* img, char* blockW, int depth, uint32_t mixColor = 0, int mixAlpha = 0);
    void drawEPic(int num, int px, int py);
    void drawEPic(int num, int px, int py, int shadow, int alpha, int depth, uint32_t mixColor, int mixAlpha);
    void drawFPic(int headnum, int num, int px, int py, int shadow, int alpha);
    void drawFPic(int headnum, int num, int px, int py, int shadow, int alpha, uint32_t mixColor, int mixAlpha);
    void drawFPic(int headnum, int num, int px, int py, int shadow, int alpha, int depth, uint32_t mixColor, int mixAlpha);
    void drawCPic(int num, int px, int py, int shadow, int alpha);
    void drawCPic(int num, int px, int py, int shadow, int alpha, uint32_t mixColor, int mixAlpha);
    void redraw();
    GuiLayer layer(std::function<void()> paint) { return GuiLayer(display, std::move(paint)); }
    GuiBackground background(std::function<void()> paint) { return GuiBackground(display, std::move(paint)); }
    void repaint();
    void paintScriptOverlays();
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
    void expandGroundOnImg(SDL_Surface* img);
    void expandGroundOnImg(SDL_Surface* img, const int16_t (&ground)[64][64], bool sceneMode);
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
    void initialSceneOnePosition(int x, int y, int x1, int y1, int w, int h, int depth);
    void initialSceneOnePosition(const SceneImage& image, int x, int y, int x1, int y1, int w, int h, int depth);
    void readTiles();
    void ensureMapTiles(MapTiles tiles);
    void ensurePortraits();
    void ensureEffects();
    void initialFonts();
    void displayImage(const char* fileName, int x, int y);
    uint32_t colColor(uint8_t num);
    void drawRectangle(SDL_Surface* sur, int x, int y, int w, int h,
    int colorin, uint32_t colorframe, int alpha);
    void drawRectangleWithoutFrame(SDL_Surface* sur, int x, int y, int w, int h,
    uint32_t colorin, int alpha);
    bool judgeInScreen(int px, int py, int w, int h, int xs, int ys);
    bool judgeInScreen(int px, int py, int w, int h, int xs, int ys,
    int xx, int yy, int xw, int yh);
    void drawSprite(const char* colorPanel, int num, int px, int py,
        const SpriteGroup& pictures,
        const char* rectArea, SDL_Surface* Image, int shadow);
    void drawSprite(const char* colorPanel, int num, int px, int py,
        const SpriteGroup& pictures,
        const char* rectArea, SDL_Surface* Image,
        int shadow, int alpha);
    void drawSprite(const char* colorPanel, int num, int px, int py,
        const SpriteGroup& pictures,
        const char* rectArea, SDL_Surface* Image,
        int shadow, int alpha,
        char* blockImageW, const char* blockPosition,
        int widthW, int heightW,
        int depth, uint32_t mixColor, int mixAlpha,
        int totalpix = 0);
    TPosition getPositionOnScreen(int x, int y, int centerX, int centerY);
    void drawText(const std::string& word, int xPos, int yPos, uint32_t color);
    void drawEngText(const std::string& word, int xPos, int yPos, uint32_t color);
    void drawShadowText(const std::string& word, int xPos, int yPos, uint32_t color1, uint32_t color2);
    void drawEngShadowText(const std::string& word, int xPos, int yPos, uint32_t color1, uint32_t color2);
    void drawBig5Text(const char* str, int xPos, int yPos, uint32_t color);
    void drawBig5ShadowText(const char* word, int xPos, int yPos, uint32_t color1, uint32_t color2);
    void drawTextWithRectNoUpdate(const std::string& word, int x, int y, int w, uint32_t color1, uint32_t color2);
    void resizeWindow(int w, int h);
    void switchFullscreen();
    void requestFrame() { if (!display.painting) display.frameRequested = true; }
    void presentFrame();
    void applyRenderScale();
    void transBlackScreen();
    int screenWidth();
    int screenHeight();
    void initializeWindow();
    void loadVirtualKeys();
    void loadInterfaceAssets();
    void prepareBattleMap(const BattleSceneImage& scene);
    void beginBattlePresentation();
    void endBattlePresentation();
    void prepareBattleAssets(const BattleStartedEvent& started);
    void cloudCreate(int num);
    void cloudCreateOnSide(int num);
    void advanceClouds();
    void changeCol();
    void advanceSceneAnimation();
    void refreshPalette();
    void invalidateMap();
    void tic();
    void toc();
    void writePalette(const PaletteWriteEvent& cue);
    const SurfaceResources& surfaces() const;
    void clearBattlePortraits();
    bool blit(SDL_Surface* from, const SDL_Rect* source, SDL_Surface* to, SDL_Rect* destination);
    void startTextInput(const SDL_Rect& area);
    void stopTextInput();
private:
    GuiDisplayState& display;
    GuiPreferences& preferences;
    AudioPlayer& audio;
    GameView view;
    GuiAnimationState& animation;
    ChineseConversion conversion;
    struct Data;
    std::unique_ptr<Data> gui;
    friend class WorldMapOverview;
    TTF_Font* chineseGlyphFont(uint32_t codepoint);
};
}
