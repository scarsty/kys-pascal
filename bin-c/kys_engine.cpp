#include "kys_gui_context.h"
#include "kys_frontend.h"
// kys_engine.cpp - 基础引擎实现
// 对应 kys_engine.pas

#include "PotConv.h"
#include "SimpleCC.h"
#include "filefunc.h"
#include "kys_draw.h"
#include "kys_engine.h"
#include "kys_text.h"
#include "kys_content_io.h"
#include "kys_main.h"
#include "kys_presenter.h"

#include <SDL3/SDL.h>
#include <SDL3_mixer/SDL_mixer.h>
#include <SDL3_ttf/SDL_ttf.h>
#ifdef __EMSCRIPTEN__
#include "kys_web.h"
#include <SDL3_image/SDL_image.h>
#include <emscripten.h>
#endif

#include <algorithm>
#include <cmath>
#include <numbers>
#include <cstdarg>
#include <cstdio>
#include <cstring>
#include <format>
#include <map>
#include <string>
#include <vector>

namespace kysppc
{

// ---- 内部辅助函数 ----

static MIX_Track* acquireSfxTrack(GuiResources& gui, MIX_Audio* audio)
{
    if (!audio)
    {
        return nullptr;
    }
    int idx = gui.sfxNextTrack;
    gui.sfxNextTrack++;
    if (gui.sfxNextTrack > 9)
    {
        gui.sfxNextTrack = 0;
    }
    if (!MIX_SetTrackAudio(gui.sfxTracks[idx], audio))
    {
        return nullptr;
    }
    return gui.sfxTracks[idx];
}

static uint8_t blendByteByPercent(uint8_t a, uint8_t b, int percent)
{
    return (uint8_t)((a * (100 - percent) + b * percent) / 100);
}

static uint32_t blendRgbaByPercent(uint32_t src, uint32_t dst, int percent)
{
    uint8_t sr = (src >> 16) & 0xFF, sg = (src >> 8) & 0xFF, sb = src & 0xFF;
    uint8_t dr = (dst >> 16) & 0xFF, dg = (dst >> 8) & 0xFF, db = dst & 0xFF;
    return (blendByteByPercent(sr, dr, percent) << 16) | (blendByteByPercent(sg, dg, percent) << 8) | blendByteByPercent(sb, db, percent);
}

// ---- 音频 ----

#ifdef __EMSCRIPTEN__
static MIX_Audio* loadMusicAudio(GuiContext& game, int number)
{
    auto path = game.content.appPath + "music/" + std::to_string(number) + ".mp3";
    if (filefunc::fileExist(path))
    {
        return MIX_LoadAudio(nullptr, path.c_str(), false);
    }
    path = game.content.appPath + "music/" + std::to_string(number) + ".mid";
    if (!filefunc::fileExist(path))
    {
        return nullptr;
    }
    auto io = SDL_IOFromFile(path.c_str(), "rb");
    if (!io)
    {
        return nullptr;
    }
    auto properties = SDL_CreateProperties();
    SDL_SetPointerProperty(properties, MIX_PROP_AUDIO_LOAD_IOSTREAM_POINTER, io);
    SDL_SetBooleanProperty(properties, MIX_PROP_AUDIO_LOAD_CLOSEIO_BOOLEAN, true);
    SDL_SetStringProperty(properties, MIX_PROP_AUDIO_DECODER_STRING, "fluidsynth");
    auto soundfont = checkFileName(game, "music/mid.sf2");
    SDL_SetStringProperty(properties, "SDL_mixer.decoder.fluidsynth.soundfont_path", soundfont.c_str());
    auto synthProperties = SDL_CreateProperties();
    SDL_SetNumberProperty(synthProperties, "synth.lock-memory", 0);
    SDL_SetNumberProperty(properties, "SDL_mixer.decoder.fluidsynth.props", synthProperties);
    auto audio = MIX_LoadAudioWithProperties(properties);
    SDL_DestroyProperties(synthProperties);
    SDL_DestroyProperties(properties);
    return audio;
}
#endif

void initialMusic(GuiContext& game)
{

    game.gui->releaseAudio();
    if (!game.gui->initializeAudio())
    {
        return;
    }
    SDL_AudioSpec spec;
    spec.freq = 22500;
    spec.format = SDL_AUDIO_S16;
    spec.channels = 2;
    game.gui->mixer = MIX_CreateMixerDevice(SDL_AUDIO_DEVICE_DEFAULT_PLAYBACK, &spec);
    if (!game.gui->mixer) return;
    game.gui->musicTrack = MIX_CreateTrack(game.gui->mixer);
    for (int i = 0; i < 10; i++)
    {
        game.gui->sfxTracks[i] = MIX_CreateTrack(game.gui->mixer);
    }
    game.gui->sfxNextTrack = 0;

#ifndef __EMSCRIPTEN__
    for (int i = 0; i < (int)game.gui->music.size(); i++)
    {
        if (game.gui->music[i])
        {
            MIX_DestroyAudio(game.gui->music[i]);
            game.gui->music[i] = nullptr;
        }
        std::string str = game.content.appPath + "music/" + std::to_string(i) + ".mp3";
        if (filefunc::fileExist(str))
        {
            game.gui->music[i] = MIX_LoadAudio(nullptr, str.c_str(), false);
        }
        else
        {
            str = game.content.appPath + "music/" + std::to_string(i) + ".mid";
            if (filefunc::fileExist(str))
            {
                // MIDI loading with FluidSynth soundfont
                SDL_IOStream* io = SDL_IOFromFile(str.c_str(), "rb");
                if (io)
                {
                    SDL_PropertiesID id = SDL_CreateProperties();
                    SDL_SetPointerProperty(id, MIX_PROP_AUDIO_LOAD_IOSTREAM_POINTER, io);
                    SDL_SetBooleanProperty(id, MIX_PROP_AUDIO_LOAD_CLOSEIO_BOOLEAN, true);
                    SDL_SetStringProperty(id, MIX_PROP_AUDIO_DECODER_STRING, "fluidsynth");
                    std::string sf2 = game.content.appPath + "music/mid.sf2";
                    if (!filefunc::fileExist(sf2))
                    {
                        sf2 = game.content.appPathCommon + "music/mid.sf2";
                    }
                    SDL_SetStringProperty(id, "SDL_mixer.decoder.fluidsynth.soundfont_path", sf2.c_str());
                    game.gui->music[i] = MIX_LoadAudioWithProperties(id);
                    SDL_DestroyProperties(id);
                    // io is closed by MIX_LoadAudioWithProperties due to closeio=true
                }
            }
            else
            {
                game.gui->music[i] = nullptr;
            }
        }
    }
    for (int i = 0; i < (int)game.gui->eSound.size(); i++)
    {
        if (game.gui->eSound[i])
        {
            MIX_DestroyAudio(game.gui->eSound[i]);
            game.gui->eSound[i] = nullptr;
        }
        std::string str = game.content.appPath + std::format("sound/e{:02d}.wav", i);
        if (filefunc::fileExist(str))
        {
            game.gui->eSound[i] = MIX_LoadAudio(nullptr, str.c_str(), false);
        }
        else
        {
            game.gui->eSound[i] = nullptr;
        }
    }
    for (int i = 0; i < (int)game.gui->aSound.size(); i++)
    {
        if (game.gui->aSound[i])
        {
            MIX_DestroyAudio(game.gui->aSound[i]);
            game.gui->aSound[i] = nullptr;
        }
        std::string str = game.content.appPath + std::format("sound/atk{:02d}.wav", i);
        if (filefunc::fileExist(str))
        {
            game.gui->aSound[i] = MIX_LoadAudio(nullptr, str.c_str(), false);
        }
        else
        {
            game.gui->aSound[i] = nullptr;
        }
    }
    // 调试: 统计加载数量
    {
        int mc = 0, ec = 0, ac = 0;
        for (int i = 0; i < (int)game.gui->music.size(); i++)
        {
            if (game.gui->music[i])
            {
                mc++;
            }
        }
        for (int i = 0; i < (int)game.gui->eSound.size(); i++)
        {
            if (game.gui->eSound[i])
            {
                ec++;
            }
        }
        for (int i = 0; i < (int)game.gui->aSound.size(); i++)
        {
            if (game.gui->aSound[i])
            {
                ac++;
            }
        }
        fprintf(stderr, "[InitialMusic] loaded: Music=%d/%d  ESound=%d/%d  ASound=%d/%d  gMixer=%p\n",
            mc, (int)game.gui->music.size(), ec, (int)game.gui->eSound.size(), ac, (int)game.gui->aSound.size(), (void*)game.gui->mixer);
    }
#endif
}

void applyAudioVolume(GuiContext& game)
{

    if (game.gui->musicTrack)
    {
        MIX_SetTrackGain(game.gui->musicTrack, (float)game.gui->volume / 100.0f);
    }
    for (MIX_Track* track : game.gui->sfxTracks)
    {
        if (track)
        {
            MIX_SetTrackGain(track, (float)game.gui->soundVolume / 100.0f);
        }
    }
}

void playMp3(GuiContext& game, int musicNum, int times, int fromBeginning)
{

    if (!game.gui->mixer)
    {
        return;
    }
    if (!game.gui->musicTrack)
    {
        return;
    }
    if (musicNum < 0 || musicNum >= (int)game.gui->music.size())
    {
        return;
    }
    if (game.gui->volume <= 0)
    {
        return;
    }
#ifdef __EMSCRIPTEN__
    if (!webMusicReady(musicNum))
    {
        webDeferMusic(*game.gui, musicNum, times, fromBeginning);
        return;
    }
    webCancelMusic(*game.gui);
    if (!game.gui->music[musicNum])
    {
        game.gui->music[musicNum] = loadMusicAudio(game, musicNum);
    }
#endif
    if (!game.gui->music[musicNum])
    {
        return;
    }
    int loops = (times == -1) ? -1 : 0;
    MIX_StopTrack(game.gui->musicTrack, 0);
    MIX_SetTrackAudio(game.gui->musicTrack, game.gui->music[musicNum]);
    if (fromBeginning == 1)
    {
        MIX_SetTrackPlaybackPosition(game.gui->musicTrack, 0);
    }
    MIX_SetTrackGain(game.gui->musicTrack, (float)game.gui->volume / 100.0f);
    MIX_SetTrackLoops(game.gui->musicTrack, loops);
    SDL_PropertiesID id = SDL_CreateProperties();
    SDL_SetNumberProperty(id, MIX_PROP_PLAY_FADE_IN_MILLISECONDS_NUMBER, 50);
    SDL_SetNumberProperty(id, MIX_PROP_PLAY_LOOPS_NUMBER, loops);
    MIX_PlayTrack(game.gui->musicTrack, id);
    SDL_DestroyProperties(id);
    game.gui->nowMusic = musicNum;
}

void playMp3(GuiContext& game, const char* filename, int times)
{

    if (!game.gui->mixer)
    {
        return;
    }
    if (!game.gui->musicTrack)
    {
        return;
    }
    if (game.gui->volume <= 0)
    {
        return;
    }
    MIX_Audio* audio = MIX_LoadAudio(nullptr, filename, false);
    if (!audio)
    {
        return;
    }
    MIX_StopTrack(game.gui->musicTrack, 0);
    MIX_SetTrackAudio(game.gui->musicTrack, nullptr);
    if (game.gui->fileMusic) MIX_DestroyAudio(game.gui->fileMusic);
    game.gui->fileMusic = audio;
    MIX_SetTrackAudio(game.gui->musicTrack, audio);
    MIX_SetTrackGain(game.gui->musicTrack, (float)game.gui->volume / 100.0f);
    int loops = (times == -1) ? -1 : 0;
    MIX_SetTrackLoops(game.gui->musicTrack, loops);
    SDL_PropertiesID id = SDL_CreateProperties();
    SDL_SetNumberProperty(id, MIX_PROP_PLAY_FADE_IN_MILLISECONDS_NUMBER, 50);
    SDL_SetNumberProperty(id, MIX_PROP_PLAY_LOOPS_NUMBER, loops);
    MIX_PlayTrack(game.gui->musicTrack, id);
    SDL_DestroyProperties(id);
}

void stopMp3(GuiContext& game, int fromBeginning)
{
#ifdef __EMSCRIPTEN__
    webCancelMusic(*game.gui);
#endif

    if (game.gui->musicTrack)
    {
        MIX_StopTrack(game.gui->musicTrack, 0);
        if (fromBeginning == 1)
        {
            MIX_SetTrackPlaybackPosition(game.gui->musicTrack, 0);
        }
    }
}

void playSound(GuiContext& game, int soundNum, int times)
{

    if (soundNum < 0 || soundNum >= (int)game.gui->eSound.size())
    {
        return;
    }
#ifdef __EMSCRIPTEN__
    if (!game.gui->eSound[soundNum])
    {
        auto path = game.content.appPath + std::format("sound/e{:02d}.wav", soundNum);
        game.gui->eSound[soundNum] = MIX_LoadAudio(nullptr, path.c_str(), false);
    }
#endif
    if (!game.gui->eSound[soundNum])
    {
        return;
    }
    MIX_Track* trk = acquireSfxTrack(*game.gui, game.gui->eSound[soundNum]);
    if (trk)
    {
        MIX_SetTrackGain(trk, (float)game.gui->soundVolume / 100.0f);
        MIX_PlayTrack(trk, 0);
    }
}

void playSound(GuiContext& game, int soundNum)
{

    playSound(game, soundNum, 0);
}

void playSound(GuiContext& game, int soundNum, int times, int x, int y, int z)
{

    playSound(game, soundNum, times);
}

void playSoundA(GuiContext& game, int soundNum, int times)
{

    if (soundNum < 0 || soundNum >= (int)game.gui->aSound.size())
    {
        return;
    }
#ifdef __EMSCRIPTEN__
    if (!game.gui->aSound[soundNum])
    {
        auto path = game.content.appPath + std::format("sound/atk{:02d}.wav", soundNum);
        game.gui->aSound[soundNum] = MIX_LoadAudio(nullptr, path.c_str(), false);
    }
#endif
    if (!game.gui->aSound[soundNum])
    {
        return;
    }
    int loops = (times == -1) ? -1 : 0;
    MIX_Track* trk = acquireSfxTrack(*game.gui, game.gui->aSound[soundNum]);
    if (trk)
    {
        MIX_SetTrackGain(trk, (float)game.gui->soundVolume / 100.0f);
        MIX_SetTrackLoops(trk, loops);
        MIX_PlayTrack(trk, 0);
    }
}

// ---- 文件读取 ----

SDL_Surface* loadSurfaceFromFile(const std::string& filename)
{
#ifdef __EMSCRIPTEN__
    return IMG_Load(filename.c_str());
#else
    return SDL_LoadSurface(filename.c_str());
#endif
}

SDL_Surface* loadSurfaceFromMem(const char* p, int len)
{
    SDL_IOStream* io = SDL_IOFromMem((void*)p, len);
    if (!io)
    {
        return nullptr;
    }
#ifdef __EMSCRIPTEN__
    SDL_Surface* s = IMG_Load_IO(io, true);
#else
    SDL_Surface* s = SDL_LoadSurface_IO(io, true);
#endif
    return s;
}

void readTiles(GuiContext& game)
{

    std::string path = game.content.appPath;
#ifdef __EMSCRIPTEN__
    readBinaryVector(path + "resource/mmap.idx", game.gui->mIdx);
    readBinaryVector(path + "resource/sdx", game.gui->sIdx);
    readBinaryVector(path + "resource/wdx", game.gui->wIdx);
    game.gui->mPicAmount = (int)game.gui->mIdx.size();
    game.gui->sPicAmount = (int)game.gui->sIdx.size();
    game.gui->bPicAmount = (int)game.gui->wIdx.size();
#else
    loadIdxGrp(path + "resource/mmap.idx", path + "resource/mmap.grp", game.gui->mIdx, game.gui->mPic);
    game.gui->mPicAmount = (int)game.gui->mIdx.size();
    loadIdxGrp(path + "resource/sdx", path + "resource/smp", game.gui->sIdx, game.gui->sPic);
    game.gui->sPicAmount = (int)game.gui->sIdx.size();
    loadIdxGrp(path + "resource/wdx", path + "resource/wmp", game.gui->wIdx, game.gui->wPic);
    game.gui->bPicAmount = (int)game.gui->wIdx.size();
#endif
#ifndef __EMSCRIPTEN__
    loadIdxGrp(path + "resource/eft.idx", path + "resource/eft.grp", game.gui->eIdx, game.gui->ePic);
    game.gui->ePicAmount = (int)game.gui->eIdx.size();
    loadIdxGrp(path + "resource/cloud.idx", path + "resource/cloud.grp", game.gui->cIdx, game.gui->cPic);
    game.gui->cPicAmount = (int)game.gui->cIdx.size();
    loadIdxGrp(path + "resource/hdgrp.idx", path + "resource/hdgrp.grp", game.gui->hIdx, game.gui->hPic);
    game.gui->hPicAmount = (int)game.gui->hIdx.size();
#else
    readBinaryVector(path + "resource/cloud.idx", game.gui->cIdx);
    game.gui->cPicAmount = static_cast<int>(game.gui->cIdx.size());
#endif
    loadIdxGrp(path + "resource/title.idx", path + "resource/title.grp", game.gui->titleIdx, game.gui->titlePic);

    // Browser builds load each fighter when the battle needs it.
#ifndef __EMSCRIPTEN__
    // 战斗图
    for (int i = 0; i < 1000; i++)
    {
        std::string fidx = path + std::format("fight/fight{:03d}.idx", i);
        std::string fgrp = path + std::format("fight/fight{:03d}.grp", i);
        if (filefunc::fileExist(fidx))
        {
            loadIdxGrp(fidx, fgrp, game.gui->fIdx[i], game.gui->fPic[i]);
        }
    }
#endif
}

void ensureMapTiles(GuiContext& game, MapTiles tiles)
{
#ifdef __EMSCRIPTEN__
    switch (tiles)
    {
    case MapTiles::World:
        if (game.gui->mPic.empty())
        {
            webLoading("正在准备大地图…");
            readBinaryVector(game.content.appPath + "resource/mmap.grp", game.gui->mPic);
            loadIdxGrp(game.content.appPath + "resource/cloud.idx", game.content.appPath + "resource/cloud.grp", game.gui->cIdx, game.gui->cPic);
        }
        break;
    case MapTiles::Scene:
        if (game.gui->sPic.empty())
        {
            webLoading("正在准备场景…");
            readBinaryVector(game.content.appPath + "resource/smp", game.gui->sPic);
        }
        break;
    case MapTiles::Battle:
        if (game.gui->wPic.empty())
        {
            webLoading("正在准备战斗…");
            readBinaryVector(game.content.appPath + "resource/wmp", game.gui->wPic);
        }
        break;
    }
#endif
}

void ensurePortraits(GuiContext& game)
{
#ifdef __EMSCRIPTEN__
    if (game.gui->hPic.empty())
    {
        game.gui->hPicAmount = loadIdxGrp(game.content.appPath + "resource/hdgrp.idx", game.content.appPath + "resource/hdgrp.grp", game.gui->hIdx, game.gui->hPic);
    }
#endif
}

void ensureEffects(GuiContext& game)
{
#ifdef __EMSCRIPTEN__
    if (game.gui->ePic.empty())
    {
        game.gui->ePicAmount = loadIdxGrp(game.content.appPath + "resource/eft.idx", game.content.appPath + "resource/eft.grp", game.gui->eIdx, game.gui->ePic);
    }
#endif
}

void initialFonts(GuiContext& game)
{
    if (game.gui->chineseFont)
    {
        return;
    }
    game.gui->chineseFont = TTF_OpenFont(checkFileName(game, game.gui->chineseFontPath).c_str(), game.gui->chineseFontSize);
    game.gui->englishFont = TTF_OpenFont(checkFileName(game, game.gui->englishFontPath).c_str(), game.gui->englishFontSize);
    SDL_Color white = { 255, 255, 255, 255 };
    SDL_Surface* text = TTF_RenderText_Solid(game.gui->chineseFont, " ", 1, white);
    if (text)
    {
        game.gui->chineseFontSpaceWidth = text->w;
        game.gui->presenter.destroy(text);
    }
}

// ---- 基本绘图 ----

uint32_t getPixel(SDL_Surface* surface, int x, int y)
{
    if (!surface)
    {
        return 0;
    }
    if (x < 0 || y < 0 || x >= surface->w || y >= surface->h)
    {
        return 0;
    }
    uint32_t* pixels = (uint32_t*)surface->pixels;
    return pixels[y * (surface->pitch / 4) + x];
}

void putPixel(GuiContext& game, SDL_Surface* surface, int x, int y, uint32_t pixel)
{

    if (!surface)
    {
        return;
    }
    if (x < 0 || y < 0 || x >= surface->w || y >= surface->h)
    {
        return;
    }
    uint32_t* pixels = (uint32_t*)surface->pixels;
    game.gui->presenter.pixel(surface, x, y, pixel);
    pixels[y * (surface->pitch / 4) + x] = pixel;
}

void displayImage(GuiContext& game, const char* fileName, int x, int y)
{

    std::string name(fileName);
    SDL_Surface* img = nullptr;
    if (name == game.gui->cachedImageName && game.gui->cachedImage)
    {
        img = game.gui->cachedImage;
    }
    else
    {
        if (game.gui->cachedImage)
        {
            game.gui->presenter.destroy(game.gui->cachedImage);
        }
        std::string fullpath = checkFileName(game, name);
        img = loadSurfaceFromFile(fullpath);
        game.gui->cachedImage = img;
        game.gui->cachedImageName = name;
    }
    if (!img)
    {
        return;
    }
    if (x < 0)
    {
        x = game.gui->centerX - img->w / 2;
    }
    if (y < 0)
    {
        y = game.gui->centerY - img->h / 2;
    }
    SDL_Rect dst = { x, y, img->w, img->h };
    game.gui->presenter.blit(img, nullptr, game.gui->screen, &dst);
}

uint32_t colColor(GuiContext& game, uint8_t num)
{

    if (num * 3 + 2 >= 768)
    {
        return 0;
    }
    return SDL_MapRGB(SDL_GetPixelFormatDetails(game.gui->screen->format),
        SDL_GetSurfacePalette(game.gui->screen),
        game.gui->aCol[num * 3] * 4, game.gui->aCol[num * 3 + 1] * 4, game.gui->aCol[num * 3 + 2] * 4);
}

void drawRectangle(GuiContext& game, SDL_Surface* sur, int x, int y, int w, int h,
    int colorin, uint32_t colorframe, int alpha)
{

    if (!sur)
    {
        return;
    }
    SDL_Surface* tempscr = SDL_CreateSurface(w + 1, h + 1,
        SDL_GetPixelFormatForMasks(32, rMask, gMask, bMask, aMask));
    if (!tempscr)
    {
        return;
    }

    uint8_t r, g, b, r1, g1, b1;
    SDL_GetRGB(colorin, SDL_GetPixelFormatDetails(tempscr->format),
        SDL_GetSurfacePalette(tempscr), &r, &g, &b);
    SDL_GetRGB(colorframe, SDL_GetPixelFormatDetails(tempscr->format),
        SDL_GetSurfacePalette(tempscr), &r1, &g1, &b1);

    game.gui->presenter.fill(tempscr, nullptr,
        SDL_MapSurfaceRGBA(tempscr, r, g, b, (uint8_t)(alpha * 255 / 100)));

    for (int i1 = 0; i1 <= w; i1++)
    {
        for (int i2 = 0; i2 <= h; i2++)
        {
            int l1 = i1 + i2;
            int l2 = -(i1 - w) + i2;
            int l3 = i1 - (i2 - h);
            int l4 = -(i1 - w) - (i2 - h);
            // 4角裁切
            if (!((l1 >= 4) && (l2 >= 4) && (l3 >= 4) && (l4 >= 4)))
            {
                putPixel(game, tempscr, i1, i2, 0);
            }
            // 框线 + 渐变alpha
            if (((l1 >= 4) && (l2 >= 4) && (l3 >= 4) && (l4 >= 4) && ((i1 == 0) || (i1 == w) || (i2 == 0) || (i2 == h))) || ((l1 == 4) || (l2 == 4) || (l3 == 4) || (l4 == 4)))
            {
                double frac = (double)i1 / w + (double)i2 / h - 1.0;
                uint8_t a = (uint8_t)(int)(250.0 - fabs(frac) * 150.0);
                putPixel(game, tempscr, i1, i2,
                    SDL_MapSurfaceRGBA(tempscr, r1, g1, b1, a));
            }
        }
    }

    SDL_Rect dst = { x, y, 0, 0 };
    game.gui->presenter.blit(tempscr, nullptr, sur, &dst);
    game.gui->presenter.destroy(tempscr);
}

void drawRectangleWithoutFrame(GuiContext& game, SDL_Surface* sur, int x, int y, int w, int h,
    uint32_t colorin, int alpha)
{

    if (!sur)
    {
        return;
    }
    SDL_Surface* temp = SDL_CreateSurface(w, h,
        SDL_GetPixelFormatForMasks(32, rMask, gMask, bMask, aMask));
    if (!temp)
    {
        return;
    }
    game.gui->presenter.fill(temp, nullptr, colorin | 0xFF000000);
    SDL_SetSurfaceAlphaMod(temp, (uint8_t)(alpha * 255 / 100));
    SDL_Rect dst = { x, y, 0, 0 };
    game.gui->presenter.blit(temp, nullptr, sur, &dst);
    game.gui->presenter.destroy(temp);
}

// ---- RLE8绘图 ----

bool judgeInScreen(GuiResources& gui, int px, int py, int w, int h, int xs, int ys)
{
    return (px + w > 0 && px - xs < screenWidth(gui) && py + h > 0 && py - ys < screenHeight(gui));
}

bool judgeInScreen(GuiResources& gui, int px, int py, int w, int h, int xs, int ys,
    int xx, int yy, int xw, int yh)
{
    return (px + w > xx && px < xx + xw && py + h > yy && py < yy + yh);
}

// 基础RLE8解码绘制 (shadow only)
void drawRle8Pic(GuiContext& game, const char* colorPanel, int num, int px, int py,
    const int* pictureOffsets, const uint8_t* pictureBytes,
    const char* rectArea, SDL_Surface* Image,
    int widthI, int heightI, int sizeI, int shadow)
{

    drawRle8Pic(game, colorPanel, num, px, py, pictureOffsets, pictureBytes, rectArea, Image,
        widthI, heightI, sizeI, shadow, 0);
}

// RLE8解码绘制 with alpha
void drawRle8Pic(GuiContext& game, const char* colorPanel, int num, int px, int py,
    const int* pictureOffsets, const uint8_t* pictureBytes,
    const char* rectArea, SDL_Surface* Image,
    int widthI, int heightI, int sizeI,
    int shadow, int alpha)
{

    drawRle8Pic(game, colorPanel, num, px, py, pictureOffsets, pictureBytes, rectArea, Image,
        widthI, heightI, sizeI, shadow, alpha,
        nullptr, nullptr, 0, 0, 0, 0, 0, 0, 0);
}

// 完整RLE8解码绘制 - 严格按照Pascal版逻辑实现
// colorPanel: 调色板指针 (每色3字节)
// num, px, py: 图片编号和绘制位置
// Pidx, Ppic: 图片索引和数据
// RectArea: 绘制范围矩形(4个int), nullptr表示全屏
// Image: 目标表面, nullptr则画到screen
// widthI, heightI, sizeI: 映像尺寸和单位大小
// shadow: 亮度调整(加到乘数4上)
// alpha: 透明度(低8位为未遮挡alpha, 高8位为被遮挡alpha)
// BlockImageW: 深度映像, 写入depth用于遮挡
// BlockPosition: 遮挡偏移(2个int: blockx, blocky)
// widthW, heightW, sizeW: BlockImageW尺寸
// depth: 绘图优先级/深度
// mixColor, mixAlpha: 混合颜色和混合度
// totalpix: 最大绘制像素数, 0表示不限制
void drawRle8Pic(GuiContext& game, const char* colorPanel, int num, int px, int py,
    const int* pictureOffsets, const uint8_t* pictureBytes,
    const char* rectArea, SDL_Surface* Image,
    int widthI, int heightI, int sizeI,
    int shadow, int alpha,
    char* blockImageW, const char* blockPosition,
    int widthW, int heightW, int sizeW,
    int depth, uint32_t mixColor, int mixAlpha, int totalpix)
{

    if (!pictureOffsets || !pictureBytes)
    {
        return;
    }
    if (num < 0)
    {
        return;
    }

    // 计算数据偏移
    int offset = 0;
    if (num != 0)
    {
        offset = pictureOffsets[num - 1];
    }

    const uint8_t* data = pictureBytes + offset;

    // RLE8头部: w(2), h(2), xs(2), ys(2)
    int16_t w = *(const int16_t*)(data);
    int16_t h = *(const int16_t*)(data + 2);
    int16_t xs = *(const int16_t*)(data + 4);
    int16_t ys = *(const int16_t*)(data + 6);
    data += 8;

    int pixdepth = 0;
    int curdepth = 0;
    int total = 0;

    if (Image == nullptr)
    {
        Image = game.gui->screen;
    }
    if (!Image)
    {
        return;
    }

    // 确定绘制区域
    SDL_Rect area;
    if (rectArea != nullptr)
    {
        area = *(const SDL_Rect*)rectArea;
    }
    else
    {
        area.x = 0;
        area.y = 0;
        area.w = Image->w;
        area.h = Image->h;
    }

    // 读取遮挡偏移
    int blockx = 0, blocky = 0;
    if (blockPosition != nullptr)
    {
        blockx = *(const int*)(blockPosition);
        blocky = *(const int*)(blockPosition + 4);
    }

    // 预解析混合色
    bool hasMixColor = (Image == game.gui->screen) && (mixAlpha != 0);
    uint8_t mixColor1 = 0, mixColor2 = 0, mixColor3 = 0, mixColor4 = 0;
    if (hasMixColor)
    {
        SDL_GetRGBA(mixColor, SDL_GetPixelFormatDetails(game.gui->screen->format),
            SDL_GetSurfacePalette(game.gui->screen),
            &mixColor1, &mixColor2, &mixColor3, &mixColor4);
    }

    int alpha1 = (alpha >> 8) & 0xFF;

    // 边界检查
    if ((w <= 1 && h <= 1) || (px - xs + w < area.x) || (px - xs >= area.x + area.w) || (py - ys + h < area.y) || (py - ys >= area.y + area.h))
    {
        return;
    }

    const uint8_t* colPanel = (const uint8_t*)colorPanel;

    // 逐行解码
    for (int iy = 1; iy <= h; iy++)
    {
        int l = *data;    // 本行entry数量 (1字节)
        data++;
        int ww = 1;    // 当前列位置, 从1开始
        int p = 0;     // 状态: 0=读跳过, 1=读像素数, >=2=逐像素绘制

        for (int ix = 1; ix <= l; ix++)
        {
            int l1 = *data;
            data++;

            if (p == 0)
            {
                // 跳过l1个空白像素
                ww = ww + l1;
                p = 1;
            }
            else if (p == 1)
            {
                // 接下来有l1个像素数据
                p = 2 + l1;
            }
            else if (p > 2)
            {
                p = p - 1;
                // l1是颜色索引, 绘制像素
                int x = ww - xs + px;
                int y = iy - ys + py;
                if (x >= area.x && y >= area.y && x < area.x + area.w && y < area.y + area.h)
                {
                    uint8_t pix1 = colPanel[l1 * 3] * (4 + shadow);
                    uint8_t pix2 = colPanel[l1 * 3 + 1] * (4 + shadow);
                    uint8_t pix3 = colPanel[l1 * 3 + 2] * (4 + shadow);
                    uint8_t pix4 = 0;

                    if (Image == game.gui->screen)
                    {
                        // 画到屏幕
                        if (hasMixColor)
                        {
                            // BlendRGBAByPercent: r = BlendByte(srcR, r, percent)
                            pix1 = (uint8_t)((mixAlpha * mixColor1 + (100 - mixAlpha) * pix1) / 100);
                            pix2 = (uint8_t)((mixAlpha * mixColor2 + (100 - mixAlpha) * pix2) / 100);
                            pix3 = (uint8_t)((mixAlpha * mixColor3 + (100 - mixAlpha) * pix3) / 100);
                            pix4 = (uint8_t)((mixAlpha * mixColor4 + (100 - mixAlpha) * pix4) / 100);
                        }

                        int isAlpha = 0;
                        if (alpha != 0)
                        {
                            if (blockImageW == nullptr)
                            {
                                isAlpha = 1;
                            }
                            else
                            {
                                // 需要遮挡判断
                                int bx = x + blockx;
                                int by = y + blocky;
                                if (bx >= 0 && bx < widthW && by >= 0 && by < heightW)
                                {
                                    pixdepth = *(const int16_t*)(blockImageW + (bx * heightW + by) * sizeW);
                                    curdepth = depth;
                                    if (pixdepth >= curdepth)
                                    {
                                        isAlpha = 1;
                                    }
                                    else
                                    {
                                        isAlpha = 0;
                                    }
                                }
                            }

                            if (isAlpha == 1 && alpha < 100)
                            {
                                uint32_t colorin = getPixel(game.gui->screen, x, y);
                                uint8_t color1, color2, color3, color4;
                                SDL_GetRGBA(colorin, SDL_GetPixelFormatDetails(game.gui->screen->format),
                                    SDL_GetSurfacePalette(game.gui->screen),
                                    &color1, &color2, &color3, &color4);
                                // BlendRGBAByPercent(pix, color, alpha)
                                int a = alpha;
                                pix1 = (uint8_t)((a * color1 + (100 - a) * pix1) / 100);
                                pix2 = (uint8_t)((a * color2 + (100 - a) * pix2) / 100);
                                pix3 = (uint8_t)((a * color3 + (100 - a) * pix3) / 100);
                                pix4 = (uint8_t)((a * color4 + (100 - a) * pix4) / 100);
                            }

                            if (isAlpha == 0 && alpha1 > 0 && alpha1 <= 100)
                            {
                                uint32_t colorin = getPixel(game.gui->screen, x, y);
                                uint8_t color1, color2, color3, color4;
                                SDL_GetRGBA(colorin, SDL_GetPixelFormatDetails(game.gui->screen->format),
                                    SDL_GetSurfacePalette(game.gui->screen),
                                    &color1, &color2, &color3, &color4);
                                pix1 = (uint8_t)((alpha1 * color1 + (100 - alpha1) * pix1) / 100);
                                pix2 = (uint8_t)((alpha1 * color2 + (100 - alpha1) * pix2) / 100);
                                pix3 = (uint8_t)((alpha1 * color3 + (100 - alpha1) * pix3) / 100);
                                pix4 = (uint8_t)((alpha1 * color4 + (100 - alpha1) * pix4) / 100);
                            }
                        }

                        uint32_t pix = SDL_MapSurfaceRGBA(game.gui->screen, pix1, pix2, pix3, 255);
                        if (alpha < 100 || pixdepth <= curdepth)
                        {
                            putPixel(game, game.gui->screen, x, y, pix);
                            total++;
                            if (totalpix > 0 && total >= totalpix)
                            {
                                return;
                            }
                        }
                    }
                    else
                    {
                        // 画到映像Image
                        if (x < widthI && y < heightI)
                        {
                            if (blockImageW != nullptr)
                            {
                                *(int16_t*)(blockImageW + (x * heightI + y) * sizeI) = (int16_t)depth;
                            }
                            uint32_t pix = SDL_MapSurfaceRGBA(game.gui->screen, pix1, pix2, pix3, 255);
                            putPixel(game, Image, x, y, pix);
                            total++;
                            if (totalpix > 0 && total >= totalpix)
                            {
                                return;
                            }
                        }
                    }
                }
                ww = ww + 1;
                if (p == 2)
                {
                    p = 0;
                }
            }
        }
    }
}

TPosition getPositionOnScreen(GuiResources& gui, int x, int y, int centerX, int centerY)
{
    TPosition p;
    p.x = -(x - centerX) * 18 + (y - centerY) * 18 + gui.centerX;
    p.y = (x - centerX) * 9 + (y - centerY) * 9 + gui.centerY;
    return p;
}

// ---- 文字编码 ----

// ---- 文字绘制 ----

static TTF_Font* chineseGlyphFont(GuiContext& game, uint32_t codepoint)
{
#ifdef __EMSCRIPTEN__
    // A BOM in the opening text has no visible glyph in either font.
    if (codepoint != 0xFEFF && !TTF_FontHasGlyph(game.gui->chineseFont, codepoint))
    {
        if (!game.gui->fullChineseFont)
        {
            game.gui->fullChineseFont = TTF_OpenFont(checkFileName(game, "resource/chinese-full.ttf").c_str(), game.gui->chineseFontSize);
        }
        return game.gui->fullChineseFont;
    }
#endif
    return game.gui->chineseFont;
}

void drawText(GuiContext& game, const std::string& word, int xPos, int yPos, uint32_t color)
{

    SDL_Surface* sur = game.gui->screen;
    if (!sur || word.empty())
    {
        return;
    }
    initialFonts(game);
    if (!game.gui->chineseFont)
    {
        return;
    }
    std::string text = word;
    if (game.gui->simple == 1)
    {
        text = game.conversion.toSimplified(game, text);
    }

    uint8_t r, g, b;
    SDL_GetRGB(color, SDL_GetPixelFormatDetails(sur->format), SDL_GetSurfacePalette(sur), &r, &g, &b);

    int len = (int)text.size();
    int i = 0;
    while (i < len)
    {
        uint8_t c = (uint8_t)text[i];

        if (c > 32 && c < 128)
        {
            // ASCII字符 - 使用EnglishFont
            int k = c;
            auto it = game.gui->glyphSurfaces.find(k);
            if (it == game.gui->glyphSurfaces.end())
            {
                SDL_Color white = { 255, 255, 255, 255 };
                char buf[2] = { (char)c, 0 };
                SDL_Surface* glyph = TTF_RenderText_Blended(game.gui->englishFont, buf, 1, white);
                if (glyph)
                {
                    game.gui->glyphSurfaces[k] = glyph;
                }
                it = game.gui->glyphSurfaces.find(k);
            }
            if (it != game.gui->glyphSurfaces.end())
            {
                SDL_Surface* glyph = it->second;
                SDL_SetSurfaceColorMod(glyph, r, g, b);
                SDL_SetSurfaceBlendMode(glyph, SDL_BLENDMODE_BLEND);
                SDL_SetSurfaceAlphaMod(glyph, 255);
                SDL_Rect dst;
                dst.x = xPos;
                dst.y = yPos + 2;
                char bytes[2] = { text[i], 0 };
                game.gui->presenter.glyph(game.gui->englishFont, bytes, dst.x, dst.y, { r, g, b, 255 });
                SDL_BlitSurface(glyph, nullptr, sur, &dst);
            }
            xPos += 10;
            i += 1;
        }
        else if (c >= 0xC0 && c < 0xE0 && i + 1 < len)
        {
            // 2字节UTF-8
            int k = (uint8_t)text[i] + 256 * (uint8_t)text[i + 1];
            auto it = game.gui->glyphSurfaces.find(k);
            if (it == game.gui->glyphSurfaces.end())
            {
                SDL_Color white = { 255, 255, 255, 255 };
                char buf[3] = { text[i], text[i + 1], 0 };
                uint32_t codepoint = ((c & 31) << 6) | ((uint8_t)text[i + 1] & 63);
                SDL_Surface* glyph = TTF_RenderText_Blended(chineseGlyphFont(game, codepoint), buf, 2, white);
                if (glyph)
                {
                    game.gui->glyphSurfaces[k] = glyph;
                }
                it = game.gui->glyphSurfaces.find(k);
            }
            if (it != game.gui->glyphSurfaces.end())
            {
                SDL_Surface* glyph = it->second;
                SDL_SetSurfaceColorMod(glyph, r, g, b);
                SDL_SetSurfaceBlendMode(glyph, SDL_BLENDMODE_BLEND);
                SDL_SetSurfaceAlphaMod(glyph, 255);
                SDL_Rect dst;
                dst.x = xPos;
                dst.y = yPos;
                char bytes[3] = { text[i], text[i + 1], 0 };
                uint32_t codepoint = ((c & 31) << 6) | ((uint8_t)text[i + 1] & 63);
                game.gui->presenter.glyph(chineseGlyphFont(game, codepoint), bytes, dst.x, dst.y, { r, g, b, 255 });
                SDL_BlitSurface(glyph, nullptr, sur, &dst);
            }
            xPos += 10;
            i += 2;
        }
        else if (c >= 0xE0 && i + 2 < len)
        {
            // 3字节UTF-8 (CJK等)
            int k = (uint8_t)text[i] + 256 * (uint8_t)text[i + 1] + 65536 * (uint8_t)text[i + 2];
            auto it = game.gui->glyphSurfaces.find(k);
            if (it == game.gui->glyphSurfaces.end())
            {
                SDL_Color white = { 255, 255, 255, 255 };
                char buf[4] = { text[i], text[i + 1], text[i + 2], 0 };
                uint32_t codepoint = ((c & 15) << 12) | (((uint8_t)text[i + 1] & 63) << 6) | ((uint8_t)text[i + 2] & 63);
                SDL_Surface* glyph = TTF_RenderText_Blended(chineseGlyphFont(game, codepoint), buf, 3, white);
                if (glyph)
                {
                    game.gui->glyphSurfaces[k] = glyph;
                }
                it = game.gui->glyphSurfaces.find(k);
            }
            if (it != game.gui->glyphSurfaces.end())
            {
                SDL_Surface* glyph = it->second;
                SDL_SetSurfaceColorMod(glyph, r, g, b);
                SDL_SetSurfaceBlendMode(glyph, SDL_BLENDMODE_BLEND);
                SDL_SetSurfaceAlphaMod(glyph, 255);
                SDL_Rect dst;
                dst.x = xPos;
                dst.y = yPos;
                char bytes[4] = { text[i], text[i + 1], text[i + 2], 0 };
                uint32_t codepoint = ((c & 15) << 12) | (((uint8_t)text[i + 1] & 63) << 6) | ((uint8_t)text[i + 2] & 63);
                game.gui->presenter.glyph(chineseGlyphFont(game, codepoint), bytes, dst.x, dst.y, { r, g, b, 255 });
                SDL_BlitSurface(glyph, nullptr, sur, &dst);
            }
            xPos += 20;
            i += 3;
        }
        else
        {
            // 空格或控制字符, 仅前进
            xPos += 10;
            i += 1;
        }
    }
}

void drawEngText(GuiContext& game, const std::string& word, int xPos, int yPos, uint32_t color)
{

    drawText(game, word, xPos, yPos + 2, color);
}

void drawShadowText(GuiContext& game, const std::string& word, int xPos, int yPos, uint32_t color1, uint32_t color2)
{

    drawText(game, word, xPos + 1, yPos, color2);
    drawText(game, word, xPos, yPos, color1);
}

void drawEngShadowText(GuiContext& game, const std::string& word, int xPos, int yPos, uint32_t color1, uint32_t color2)
{

    drawShadowText(game, word, xPos, yPos, color1, color2);
}

void drawBig5Text(GuiContext& game, const char* str, int xPos, int yPos, uint32_t color)
{

    std::string utf8 = cp950toutf8(str);
    drawText(game, utf8, xPos, yPos, color);
}

void drawBig5ShadowText(GuiContext& game, const char* word, int xPos, int yPos, uint32_t color1, uint32_t color2)
{

    std::string utf8 = cp950toutf8(word);
    drawText(game, utf8, xPos + 1, yPos, color2);
    drawText(game, utf8, xPos, yPos, color1);
}

void drawTextWithRect(GuiContext& game, const std::string& word, int x, int y, int w, uint32_t color1, uint32_t color2)
{

    if (w < 0)
    {
        w = drawLength(word) * 10 + 7;
    }
    drawRectangle(game, game.gui->screen, x, y, w, 28, 0, colColor(game, 0xFF), 50);
    drawShadowText(game, word, x + 3, y + 3, color1, color2);
    updateScreen(game, game.gui->screen, x, y, w + 1, 29);
}

void drawTextWithRectNoUpdate(GuiContext& game, const std::string& word, int x, int y, int w, uint32_t color1, uint32_t color2)
{

    if (w < 0)
    {
        w = drawLength(word) * 10 + 7;
    }
    drawRectangle(game, game.gui->screen, x, y, w, 28, 0, colColor(game, 0xFF), 50);
    drawShadowText(game, word, x + 3, y + 3, color1, color2);
}

// ---- 屏幕管理 ----

void applyRenderScale(GuiResources& gui)
{
    if (gui.screenTexture)
    {
        SDL_SetTextureScaleMode(gui.screenTexture, gui.smooth == 0 ? SDL_SCALEMODE_NEAREST : SDL_SCALEMODE_LINEAR);
    }
}

void updateScreen(GuiContext& game, SDL_Surface* scr1, int x, int y, int w, int h)
{

    if (!game.gui->renderer || !scr1)
    {
        return;
    }

    SDL_Rect dest = { x, y, w, h };
    if (w <= 0)
    {
        dest.w = game.gui->centerX * 2;
    }
    if (h <= 0)
    {
        dest.h = game.gui->centerY * 2;
    }

    if (scr1 == game.gui->screen)
    {
#ifdef __EMSCRIPTEN__
        webPollMusic(game);
#endif
        void* p = (void*)((uintptr_t)game.gui->screen->pixels + y * game.gui->screen->pitch + x * 4);
        SDL_UpdateTexture(game.gui->screenTexture, &dest, p, game.gui->screen->pitch);
        if (!game.gui->presenter.present(game.gui->renderer))
        {
            SDL_RenderTexture(game.gui->renderer, game.gui->screenTexture, nullptr, nullptr);
        }
        SDL_RenderPresent(game.gui->renderer);
#ifdef __EMSCRIPTEN__
        EM_ASM({ Module.gamePresented(); });
#endif
    }
}

void updateAllScreen(GuiContext& game)
{

    if (game.gui->screen)
    {
        updateScreen(game, game.gui->screen, 0, 0, game.gui->centerX * 2, game.gui->centerY * 2);
    }
}

void transBlackScreen(GuiContext& game)
{

    drawRectangleWithoutFrame(game, game.gui->screen, 0, 0, game.gui->centerX * 2, game.gui->centerY * 2, 0, 50);
}

void resizeWindow(GuiResources& gui, int w, int h)
{
    gui.resolutionX = w;
    gui.resolutionY = h;
}

void switchFullscreen(GuiContext& game)
{
    if (!game.gui->window)
    {
        return;
    }
    bool targetFullscreen = (game.gui->fullscreen == 0);
    SDL_SetWindowFullscreen(game.gui->window, targetFullscreen);

    uint64_t flags = SDL_GetWindowFlags(game.gui->window);
    game.gui->fullscreen = (flags & SDL_WINDOW_FULLSCREEN) ? 1 : 0;
    SDL_GetWindowSize(game.gui->window, &game.gui->resolutionX, &game.gui->resolutionY);
    updateAllScreen(game);
}

void getMouseState(GuiResources& gui, int& x, int& y)
{
    float fx, fy;
    SDL_GetMouseState(&fx, &fy);
    x = (int)(fx * screenWidth(gui) / gui.resolutionX + 0.5f);
    y = (int)(fy * screenHeight(gui) / gui.resolutionY + 0.5f);
}

void getMousePosition(GuiResources& gui, int& x, int& y, int x0, int y0, int yp)
{
    float px, py;
    SDL_GetMouseState(&px, &py);
    getMapPositionFromScreen(gui, x, y, px, py, x0, y0, yp);
}

void getMapPositionFromScreen(GuiResources& gui, int& x, int& y, float px, float py, int x0, int y0, int yp)
{
    int x1 = (int)(px * screenWidth(gui) / gui.resolutionX + 0.5f);
    int y1 = (int)(py * screenHeight(gui) / gui.resolutionY + 0.5f);
    x = (-x1 + gui.centerX + 2 * (y1 + yp) - 2 * gui.centerY + 18) / 36 + x0;
    y = (x1 - gui.centerX + 2 * (y1 + yp) - 2 * gui.centerY + 18) / 36 + y0;
}

bool mouseInRegion(GuiResources& gui, int x, int y, int w, int h)
{
    int mx, my;
    getMouseState(gui, mx, my);
    return mx >= x && mx < x + w && my >= y && my < y + h;
}

bool mouseInRegion(GuiResources& gui, int x, int y, int w, int h, int& x1, int& y1)
{
    getMouseState(gui, x1, y1);
    return x1 >= x && x1 < x + w && y1 >= y && y1 < y + h;
}

void cleanKeyValue(GuiResources& gui)
{
    gui.event.key.key = 0;
    gui.event.button.button = 0;
}

// ---- 事件处理 ----

bool inReturn(GuiResources& gui, int x, int y)
{
    return inRegion(x, y, gui.virtualAx, gui.virtualAy, 100, 100);
}

bool inEscape(GuiResources& gui, int x, int y)
{
    return inRegion(x, y, gui.virtualBx, gui.virtualBy, 100, 100);
}

uint32_t inVirtualKey(GuiResources& gui, int x, int y, uint32_t& key)
{
    int crossX = gui.virtualCrossX;
    int crossY = gui.virtualCrossY;
    int keySize = gui.virtualKeySize;

    uint32_t result = 0;

    // Tab区域1: 右下角 200x200（与Pascal版一致）
    if (inRegion(x, y, gui.centerX * 2 - 200, gui.centerY * 2 - 200, 200, 200))
    {
        result = SDLK_TAB;
    }
    // Tab区域2: 十字键左侧+下方大区域
    if (inRegion(x, y, 0, crossY, keySize * 2 + crossX, gui.centerY * 2 - crossY))
    {
        result = SDLK_TAB;
    }
    // Up button
    if (inRegion(x, y, crossX, crossY, keySize, keySize))
    {
        result = SDLK_UP;
    }
    // Left button
    if (inRegion(x, y, crossX - keySize, crossY + keySize, keySize, keySize))
    {
        result = SDLK_LEFT;
    }
    // Down button
    if (inRegion(x, y, crossX, crossY + keySize * 2, keySize, keySize))
    {
        result = SDLK_DOWN;
    }
    // Right button
    if (inRegion(x, y, crossX + keySize, crossY + keySize, keySize, keySize))
    {
        result = SDLK_RIGHT;
    }

    key = result;
    return result;
}

bool eventFilter(void* p, SDL_Event* e)
{
    auto& game = *static_cast<GuiContext*>(p);
    switch (e->type)
    {
    case SDL_EVENT_FINGER_UP:
    case SDL_EVENT_FINGER_DOWN:
    case SDL_EVENT_GAMEPAD_AXIS_MOTION:
    case SDL_EVENT_GAMEPAD_BUTTON_DOWN:
    case SDL_EVENT_GAMEPAD_BUTTON_UP:
        return false;
    case SDL_EVENT_FINGER_MOTION:
        if (game.gui->cellPhone == 0)
        {
            return false;
        }
        return true;
    case SDL_EVENT_DID_ENTER_FOREGROUND:
        playMp3(game, game.gui->nowMusic, -1, 0);
        return true;
    case SDL_EVENT_DID_ENTER_BACKGROUND:
        stopMp3(game);
        return true;
    }
    return true;
}

uint32_t checkBasicEvent(GuiContext& game)
{

    // 刷掉无用事件
    SDL_FlushEvent(SDL_EVENT_MOUSE_WHEEL);
    SDL_FlushEvent(SDL_EVENT_JOYSTICK_AXIS_MOTION);
    SDL_FlushEvent(SDL_EVENT_FINGER_MOTION);
    if (game.gui->cellPhone == 1)
    {
        SDL_FlushEvent(SDL_EVENT_MOUSE_MOTION);
    }

    /*
    if (CellPhone == 1 && ShowVirtualKey != 0)
    {
        int mx, my;
        SDL_GetMouseState2(mx, my);
        inVirtualKey(*game.gui, mx, my, VirtualKeyValue);
    }
    else
    {
        VirtualKeyValue = 0;
    }*/

    // 检测ESC键抬起，设置全局标志（防止自动战斗动画消耗事件后被后续事件覆盖）
    if (game.gui->event.type == SDL_EVENT_KEY_UP && game.gui->event.key.key == SDLK_ESCAPE)
    {
        game.gui->battleAutoEscapePressed = true;
    }

    uint32_t result = game.gui->event.type;
    switch (game.gui->event.type)
    {
    case SDL_EVENT_JOYSTICK_BUTTON_UP:
        game.gui->event.type = SDL_EVENT_KEY_UP;
        if (game.gui->event.jbutton.button == game.gui->joyEscape)
        {
            game.gui->event.key.key = SDLK_ESCAPE;
        }
        else if (game.gui->event.jbutton.button == game.gui->joyReturn)
        {
            game.gui->event.key.key = SDLK_RETURN;
        }
        else if (game.gui->event.jbutton.button == game.gui->joyUp)
        {
            game.gui->event.key.key = SDLK_UP;
        }
        else if (game.gui->event.jbutton.button == game.gui->joyDown)
        {
            game.gui->event.key.key = SDLK_DOWN;
        }
        else if (game.gui->event.jbutton.button == game.gui->joyLeft)
        {
            game.gui->event.key.key = SDLK_LEFT;
        }
        else if (game.gui->event.jbutton.button == game.gui->joyRight)
        {
            game.gui->event.key.key = SDLK_RIGHT;
        }
        break;
    case SDL_EVENT_JOYSTICK_BUTTON_DOWN:
        game.gui->event.type = SDL_EVENT_KEY_DOWN;
        if (game.gui->event.jbutton.button == game.gui->joyUp)
        {
            game.gui->event.key.key = SDLK_UP;
        }
        else if (game.gui->event.jbutton.button == game.gui->joyDown)
        {
            game.gui->event.key.key = SDLK_DOWN;
        }
        else if (game.gui->event.jbutton.button == game.gui->joyLeft)
        {
            game.gui->event.key.key = SDLK_LEFT;
        }
        else if (game.gui->event.jbutton.button == game.gui->joyRight)
        {
            game.gui->event.key.key = SDLK_RIGHT;
        }
        break;
    case SDL_EVENT_QUIT:
        quitConfirm(game);
        break;
    case SDL_EVENT_WINDOW_RESIZED:
        resizeWindow(*game.gui, game.gui->event.window.data1, game.gui->event.window.data2);
        updateAllScreen(game);
        break;
    case SDL_EVENT_DID_ENTER_FOREGROUND:
        playMp3(game, game.gui->nowMusic, -1, 0);
        break;
    case SDL_EVENT_DID_ENTER_BACKGROUND:
        stopMp3(game, 0);
        break;
    case SDL_EVENT_FINGER_MOTION:
        /*if (CellPhone == 1)
        {
            if (event.tfinger.fingerID == 1)
            {
                uint32_t msCount = SDL_GetTicks() - FingerTick;
                uint32_t msWait = 50;
                if (BattleSelecting)
                {
                    msWait = 100;
                }
                if (msCount > 500)
                {
                    FingerCount = 1;
                }
                if ((FingerCount <= 2 && msCount > 200) || (FingerCount > 2 && msCount > msWait))
                {
                    FingerCount++;
                    FingerTick = SDL_GetTicks();
                    event.type = SDL_EVENT_KEY_DOWN;
                    event.key.key = AngleToDirection(event.tfinger.dy, event.tfinger.dx);
                }
            }
        }*/
        break;
    case SDL_EVENT_MOUSE_MOTION:
        /*if (CellPhone == 1)
        {
            FingerCount = 0;
            int mx, my;
            SDL_GetMouseState2(mx, my);
            if (inEscape(*game.gui, mx, my))
            {
                event.type = 0;
            }
            if (inReturn(*game.gui, mx, my))
            {
                event.type = 0;
            }
            inVirtualKey(*game.gui, mx, my, VirtualKeyValue);
        }*/
        break;
    case SDL_EVENT_MOUSE_BUTTON_DOWN:
        /*if (CellPhone == 1 && ShowVirtualKey != 0)
        {
            int mx, my;
            SDL_GetMouseState2(mx, my);
            inVirtualKey(*game.gui, mx, my, VirtualKeyValue);
            if (VirtualKeyValue != 0)
            {
                event.type = SDL_EVENT_KEY_DOWN;
                event.key.key = VirtualKeyValue;
            }
        }*/
        break;    // 必须break，避免fallthrough到KEY_UP/MOUSE_BUTTON_UP
    case SDL_EVENT_KEY_UP:
    case SDL_EVENT_MOUSE_BUTTON_UP:
        /*if (CellPhone == 1 && event.type == SDL_EVENT_MOUSE_BUTTON_UP && event.button.button == SDL_BUTTON_LEFT)
        {
            int mx, my;
            SDL_GetMouseState2(mx, my);
            inVirtualKey(*game.gui, mx, my, VirtualKeyValue);
            if (inEscape(*game.gui, mx, my))
            {
                event.button.button = SDL_BUTTON_RIGHT;
                event.key.key = SDLK_ESCAPE;
                BattleAutoEscapePressed = true;
                kyslog("Change to escape");
            }
            else if (inReturn(*game.gui, mx, my))
            {
                event.type = SDL_EVENT_KEY_UP;
                event.key.key = SDLK_RETURN;
                kyslog("Change to return");
            }
            else if (ShowVirtualKey != 0 && VirtualKeyValue != 0)
            {
                event.type = SDL_EVENT_KEY_UP;
                event.key.key = VirtualKeyValue;
            }
            else if (Where == 2 && BattleSelecting)
            {
                event.button.button = 0;
            }
            if (FingerCount >= 1)
            {
                event.button.button = 0;
            }
        }*/
        if (game.gui->event.key.key == SDLK_KP_ENTER)
        {
            game.gui->event.key.key = SDLK_RETURN;
        }
        break;
    }
    return result;
}

void quitConfirm(GuiContext& game)
{
    if (game.gui->exitGame == 0 || game.gui->askingQuit)
    {
        requestQuit();
        return;
    }
    if (game.gui->askingQuit)
    {
        return;
    }
    game.gui->askingQuit = true;
    SurfacePtr quitBackground(SDL_CreateSurface(game.gui->screen->w, game.gui->screen->h, game.gui->screen->format), SurfaceDeleter{&game.gui->presenter});
    auto* tempscr = quitBackground.get();
    game.gui->presenter.blit(game.gui->screen, nullptr, tempscr, nullptr);
    game.gui->presenter.blit(tempscr, nullptr, game.gui->screen, nullptr);
    drawRectangleWithoutFrame(game, game.gui->screen, 0, 0, screenWidth(*game.gui), screenHeight(*game.gui), 0, 50);
    updateScreen(game, game.gui->screen, 0, 0, screenWidth(*game.gui), screenHeight(*game.gui));
    std::string menuStr[2] = { "取消", "確認" };
    if (commonMenu(game, game.gui->centerX * 2 - 50, 2, 45, 1, menuStr) == 1)
    {
        requestQuit();
    }
    redraw(game);
    game.gui->presenter.blit(tempscr, nullptr, game.gui->screen, nullptr);
    updateScreen(game, game.gui->screen, 0, 0, screenWidth(*game.gui), screenHeight(*game.gui));

    game.gui->askingQuit = false;
}

int angleToDirection(GuiResources& gui, double y, double x)
{
    // 与Pascal版一致: arctan2(-y, x)，方向区域各占PI/2
    double angle = atan2(-y, x);
    const double angleregion = std::numbers::pi / 4;
    int result = 0;
    if (fabs(angle + std::numbers::pi / 8) < angleregion)
    {
        result = SDLK_RIGHT;
    }
    if (fabs(angle - std::numbers::pi * 3 / 8) < angleregion)
    {
        result = SDLK_UP;
    }
    if (fabs(angle - std::numbers::pi * 7 / 8) < angleregion || angle < -std::numbers::pi * 7 / 8)
    {
        result = SDLK_LEFT;
    }
    if (fabs(angle + std::numbers::pi * 5 / 8) < angleregion)
    {
        result = SDLK_DOWN;
    }
    if (gui.screenRotate == 1)
    {
        if (result == SDLK_UP)
        {
            result = SDLK_LEFT;
        }
        else if (result == SDLK_DOWN)
        {
            result = SDLK_RIGHT;
        }
        else if (result == SDLK_LEFT)
        {
            result = SDLK_DOWN;
        }
        else if (result == SDLK_RIGHT)
        {
            result = SDLK_UP;
        }
    }
    return result;
}

// ---- 辅助函数 ----

int drawLength(const std::string& str)
{
    int len = 0;
    int i = 0;
    int slen = (int)str.size();
    while (i < slen)
    {
        int charlen = utf8follow(str[i]);
        len += (charlen >= 3) ? 2 : 1;
        i += charlen;
    }
    return len;
}

int drawLength(const char* p)
{
    if (!p)
    {
        return 0;
    }
    return drawLength(std::string(p));
}

void swap(uint32_t& x, uint32_t& y)
{
    uint32_t t = x;
    x = y;
    y = t;
}

int regionParameter(int x, int x1, int x2)
{
    if (x < x1)
    {
        return x1;
    }
    if (x > x2)
    {
        return x2;
    }
    return x;
}

void quickSortB(TBuildInfo* a, int l, int r)
{
    if (l >= r)
    {
        return;
    }
    int i = l, j = r;
    TBuildInfo pivot = a[(l + r) / 2];
    while (i <= j)
    {
        while (a[i].c < pivot.c)
        {
            i++;
        }
        while (a[j].c > pivot.c)
        {
            j--;
        }
        if (i <= j)
        {
            TBuildInfo tmp = a[i];
            a[i] = a[j];
            a[j] = tmp;
            i++;
            j--;
        }
    }
    if (l < j)
    {
        quickSortB(a, l, j);
    }
    if (i < r)
    {
        quickSortB(a, i, r);
    }
}

void changeCol(GuiContext& game)
{

    uint32_t now = SDL_GetTicks();
    if (game.gui->nightEffect == 1)
    {
        game.gui->nowTime += 0.3;
        if (game.gui->nowTime > 1440)
        {
            game.gui->nowTime = 0;
        }
        double p = game.gui->nowTime / 1440.0;
        if (p > 0.5)
        {
            p = 1.0 - p;
        }
        double p0 = 0.6 + p;
        double p1 = 0.6 + p;
        double p2 = 1.0 - 0.4 / 1.3 + p / 1.3;
        for (int i = 0; i < 256; i++)
        {
            int b = i * 3;
            game.gui->aCol1[b] = (uint8_t)std::min((int)(game.gui->aCol2[b] * p0), 63);
            game.gui->aCol1[b + 1] = (uint8_t)std::min((int)(game.gui->aCol2[b + 1] * p1), 63);
            game.gui->aCol1[b + 2] = (uint8_t)std::min((int)(game.gui->aCol2[b + 2] * p2), 63);
        }
        memcpy(game.gui->aCol, game.gui->aCol1, 768);
    }

    int add0 = 0xE0;
    int len = 8;
    int a = now / 200 % len;
    memcpy(game.gui->aCol + add0 * 3 + a * 3, game.gui->aCol1 + add0 * 3, (len - a) * 3);
    memcpy(game.gui->aCol + add0 * 3, game.gui->aCol1 + add0 * 3 + (len - a) * 3, a * 3);

    add0 = 0xF4;
    len = 9;
    a = now / 200 % len;
    memcpy(game.gui->aCol + add0 * 3 + a * 3, game.gui->aCol1 + add0 * 3, (len - a) * 3);
    memcpy(game.gui->aCol + add0 * 3, game.gui->aCol1 + add0 * 3 + (len - a) * 3, a * 3);
}

// ---- 简繁转换 ----

// ---- 调试 ----

void tic(GuiResources& gui)
{
    gui.timerStart = SDL_GetTicksNS();
}

void toc(GuiResources& gui)
{
    uint64_t now = SDL_GetTicksNS();
    kyslog("toc: %llu ms", (unsigned long long)(now - gui.timerStart) / 1000000);
}

void kyslog(const char* fmt, ...)
{
    va_list args;
    va_start(args, fmt);
    vfprintf(stderr, fmt, args);
    va_end(args);
    fprintf(stderr, "\n");
    fflush(stderr);
}

bool inRegion(int x1, int y1, int x, int y, int w, int h)
{
    return x1 >= x && x1 < x + w && y1 >= y && y1 < y + h;
}

} // namespace kysppc
