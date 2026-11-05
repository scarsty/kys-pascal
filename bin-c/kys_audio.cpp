#include "kys_gui_context.h"
#include "kys_frontend.h"

#include "PotConv.h"
#include "SimpleCC.h"
#include "filefunc.h"
#include "kys_draw.h"
#include "kys_text.h"
#include "kys_content_io.h"
#include "kys_audio.h"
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

static MIX_Track* acquireSfxTrack(GuiResources& gui, MIX_Audio* audio)
{
    if (!audio)
    {
        return nullptr;
    }
    int idx = gui.audio.sfxNextTrack;
    gui.audio.sfxNextTrack++;
    if (gui.audio.sfxNextTrack > 9)
    {
        gui.audio.sfxNextTrack = 0;
    }
    if (!MIX_SetTrackAudio(gui.audio.sfxTracks[idx], audio))
    {
        return nullptr;
    }
    return gui.audio.sfxTracks[idx];
}

// ---- 音频 ----

#ifdef __EMSCRIPTEN__
static MIX_Audio* loadMusicAudio(GuiContext& game, int number)
{
    auto path = game.view.content.appPath + "music/" + std::to_string(number) + ".mp3";
    if (filefunc::fileExist(path))
    {
        return MIX_LoadAudio(nullptr, path.c_str(), false);
    }
    path = game.view.content.appPath + "music/" + std::to_string(number) + ".mid";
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
    auto soundfont = checkFileName(game.view, "music/mid.sf2");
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
    game.gui->audio.mixer = MIX_CreateMixerDevice(SDL_AUDIO_DEVICE_DEFAULT_PLAYBACK, &spec);
    if (!game.gui->audio.mixer) return;
    game.gui->audio.musicTrack = MIX_CreateTrack(game.gui->audio.mixer);
    for (int i = 0; i < 10; i++)
    {
        game.gui->audio.sfxTracks[i] = MIX_CreateTrack(game.gui->audio.mixer);
    }
    game.gui->audio.sfxNextTrack = 0;

#ifndef __EMSCRIPTEN__
    for (int i = 0; i < (int)game.gui->audio.music.size(); i++)
    {
        std::string str = game.view.content.appPath + "music/" + std::to_string(i) + ".mp3";
        if (filefunc::fileExist(str))
        {
            game.gui->audio.music[i] = MIX_LoadAudio(nullptr, str.c_str(), false);
        }
        else
        {
            str = game.view.content.appPath + "music/" + std::to_string(i) + ".mid";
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
                    std::string sf2 = game.view.content.appPath + "music/mid.sf2";
                    if (!filefunc::fileExist(sf2))
                    {
                        sf2 = game.view.content.appPathCommon + "music/mid.sf2";
                    }
                    SDL_SetStringProperty(id, "SDL_mixer.decoder.fluidsynth.soundfont_path", sf2.c_str());
                    game.gui->audio.music[i] = MIX_LoadAudioWithProperties(id);
                    SDL_DestroyProperties(id);
                    // io is closed by MIX_LoadAudioWithProperties due to closeio=true
                }
            }
            else
            {
                game.gui->audio.music[i] = nullptr;
            }
        }
    }
    for (int i = 0; i < (int)game.gui->audio.eSound.size(); i++)
    {
        std::string str = game.view.content.appPath + std::format("sound/e{:02d}.wav", i);
        if (filefunc::fileExist(str))
        {
            game.gui->audio.eSound[i] = MIX_LoadAudio(nullptr, str.c_str(), false);
        }
        else
        {
            game.gui->audio.eSound[i] = nullptr;
        }
    }
    for (int i = 0; i < (int)game.gui->audio.aSound.size(); i++)
    {
        std::string str = game.view.content.appPath + std::format("sound/atk{:02d}.wav", i);
        if (filefunc::fileExist(str))
        {
            game.gui->audio.aSound[i] = MIX_LoadAudio(nullptr, str.c_str(), false);
        }
        else
        {
            game.gui->audio.aSound[i] = nullptr;
        }
    }
    // 调试: 统计加载数量
    {
        int mc = 0, ec = 0, ac = 0;
        for (int i = 0; i < (int)game.gui->audio.music.size(); i++)
        {
            if (game.gui->audio.music[i])
            {
                mc++;
            }
        }
        for (int i = 0; i < (int)game.gui->audio.eSound.size(); i++)
        {
            if (game.gui->audio.eSound[i])
            {
                ec++;
            }
        }
        for (int i = 0; i < (int)game.gui->audio.aSound.size(); i++)
        {
            if (game.gui->audio.aSound[i])
            {
                ac++;
            }
        }
        fprintf(stderr, "[InitialMusic] loaded: Music=%d/%d  ESound=%d/%d  ASound=%d/%d  gMixer=%p\n",
            mc, (int)game.gui->audio.music.size(), ec, (int)game.gui->audio.eSound.size(), ac, (int)game.gui->audio.aSound.size(), (void*)game.gui->audio.mixer);
    }
#endif
}

void applyAudioVolume(GuiContext& game)
{

    if (game.gui->audio.musicTrack)
    {
        MIX_SetTrackGain(game.gui->audio.musicTrack, (float)game.gui->volume / 100.0f);
    }
    for (MIX_Track* track : game.gui->audio.sfxTracks)
    {
        if (track)
        {
            MIX_SetTrackGain(track, (float)game.gui->soundVolume / 100.0f);
        }
    }
}

void playMp3(GuiContext& game, int musicNum, int times, int fromBeginning)
{

    if (!game.gui->audio.mixer)
    {
        return;
    }
    if (!game.gui->audio.musicTrack)
    {
        return;
    }
    if (musicNum < 0 || musicNum >= (int)game.gui->audio.music.size())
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
    if (!game.gui->audio.music[musicNum])
    {
        game.gui->audio.music[musicNum] = loadMusicAudio(game, musicNum);
    }
#endif
    if (!game.gui->audio.music[musicNum])
    {
        return;
    }
    int loops = (times == -1) ? -1 : 0;
    MIX_StopTrack(game.gui->audio.musicTrack, 0);
    MIX_SetTrackAudio(game.gui->audio.musicTrack, game.gui->audio.music[musicNum]);
    if (fromBeginning == 1)
    {
        MIX_SetTrackPlaybackPosition(game.gui->audio.musicTrack, 0);
    }
    MIX_SetTrackGain(game.gui->audio.musicTrack, (float)game.gui->volume / 100.0f);
    MIX_SetTrackLoops(game.gui->audio.musicTrack, loops);
    SDL_PropertiesID id = SDL_CreateProperties();
    SDL_SetNumberProperty(id, MIX_PROP_PLAY_FADE_IN_MILLISECONDS_NUMBER, 50);
    SDL_SetNumberProperty(id, MIX_PROP_PLAY_LOOPS_NUMBER, loops);
    MIX_PlayTrack(game.gui->audio.musicTrack, id);
    SDL_DestroyProperties(id);
    game.gui->nowMusic = musicNum;
}

void playMp3(GuiContext& game, const char* filename, int times)
{

    if (!game.gui->audio.mixer)
    {
        return;
    }
    if (!game.gui->audio.musicTrack)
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
    MIX_StopTrack(game.gui->audio.musicTrack, 0);
    MIX_SetTrackAudio(game.gui->audio.musicTrack, nullptr);
    game.gui->audio.fileMusic = audio;
    MIX_SetTrackAudio(game.gui->audio.musicTrack, audio);
    MIX_SetTrackGain(game.gui->audio.musicTrack, (float)game.gui->volume / 100.0f);
    int loops = (times == -1) ? -1 : 0;
    MIX_SetTrackLoops(game.gui->audio.musicTrack, loops);
    SDL_PropertiesID id = SDL_CreateProperties();
    SDL_SetNumberProperty(id, MIX_PROP_PLAY_FADE_IN_MILLISECONDS_NUMBER, 50);
    SDL_SetNumberProperty(id, MIX_PROP_PLAY_LOOPS_NUMBER, loops);
    MIX_PlayTrack(game.gui->audio.musicTrack, id);
    SDL_DestroyProperties(id);
}

void stopMp3(GuiContext& game, int fromBeginning)
{
#ifdef __EMSCRIPTEN__
    webCancelMusic(*game.gui);
#endif

    if (game.gui->audio.musicTrack)
    {
        MIX_StopTrack(game.gui->audio.musicTrack, 0);
        if (fromBeginning == 1)
        {
            MIX_SetTrackPlaybackPosition(game.gui->audio.musicTrack, 0);
        }
    }
}

void playSound(GuiContext& game, int soundNum, int times)
{

    if (soundNum < 0 || soundNum >= (int)game.gui->audio.eSound.size())
    {
        return;
    }
#ifdef __EMSCRIPTEN__
    if (!game.gui->audio.eSound[soundNum])
    {
        auto path = game.view.content.appPath + std::format("sound/e{:02d}.wav", soundNum);
        game.gui->audio.eSound[soundNum] = MIX_LoadAudio(nullptr, path.c_str(), false);
    }
#endif
    if (!game.gui->audio.eSound[soundNum])
    {
        return;
    }
    MIX_Track* trk = acquireSfxTrack(*game.gui, game.gui->audio.eSound[soundNum]);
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

    if (soundNum < 0 || soundNum >= (int)game.gui->audio.aSound.size())
    {
        return;
    }
#ifdef __EMSCRIPTEN__
    if (!game.gui->audio.aSound[soundNum])
    {
        auto path = game.view.content.appPath + std::format("sound/atk{:02d}.wav", soundNum);
        game.gui->audio.aSound[soundNum] = MIX_LoadAudio(nullptr, path.c_str(), false);
    }
#endif
    if (!game.gui->audio.aSound[soundNum])
    {
        return;
    }
    int loops = (times == -1) ? -1 : 0;
    MIX_Track* trk = acquireSfxTrack(*game.gui, game.gui->audio.aSound[soundNum]);
    if (trk)
    {
        MIX_SetTrackGain(trk, (float)game.gui->soundVolume / 100.0f);
        MIX_SetTrackLoops(trk, loops);
        MIX_PlayTrack(trk, 0);
    }
}


} // namespace kysppc
