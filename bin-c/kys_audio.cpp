#include "kys_audio.h"
#include "kys_resource_handle.h"
#include "filefunc.h"
#include <SDL3_mixer/SDL_mixer.h>
#include <format>
#include <vector>
#ifdef __EMSCRIPTEN__
#include "kys_web.h"
#endif

namespace kysppc
{
using AudioHandle = ResourceHandle<MIX_Audio, MIX_DestroyAudio>;
using MixerHandle = ResourceHandle<MIX_Mixer, MIX_DestroyMixer>;

struct AudioPlayer::Impl
{
    std::vector<AudioHandle> music, eSound, aSound;
    AudioHandle fileMusic;
    MixerHandle mixer;
    MIX_Track* musicTrack = nullptr;
    MIX_Track* sfxTracks[10] = {};
    int sfxNextTrack = 0;
    int nowMusic = -1;
    int pendingTrack = -1, pendingTimes = -1, pendingFromBeginning = 1;
    int volume = 30, soundVolume = 30;
    bool initialized = false;
    std::string appPath, commonPath;
};

AudioPlayer::AudioPlayer() : impl_(std::make_unique<Impl>()) {}
AudioPlayer::~AudioPlayer()
{
    reset();
    if (impl_->initialized) MIX_Quit();
}
void AudioPlayer::configure(size_t music, size_t effects, size_t attacks)
{
    impl_->music.resize(music);
    impl_->eSound.resize(effects);
    impl_->aSound.resize(attacks);
}
size_t AudioPlayer::musicCount() const { return impl_->music.size(); }
size_t AudioPlayer::soundCount() const { return impl_->eSound.size(); }
int AudioPlayer::currentMusic() const { return impl_->nowMusic; }
bool AudioPlayer::available() const { return impl_->mixer.get() != nullptr; }
void AudioPlayer::reset()
{
    // The mixer owns its tracks, which borrow audio from the caches.
    impl_->mixer.reset();
    impl_->musicTrack = nullptr;
    for (auto& track : impl_->sfxTracks) track = nullptr;
    impl_->sfxNextTrack = 0;
    for (auto& audio : impl_->music) audio.reset();
    for (auto& audio : impl_->eSound) audio.reset();
    for (auto& audio : impl_->aSound) audio.reset();
    impl_->fileMusic.reset();
    impl_->pendingTrack = -1;
}
std::string AudioPlayer::resolveResource(const char* name) const
{
    auto path = impl_->appPath + name;
    return filefunc::fileExist(path) ? path : impl_->commonPath + name;
}
void AudioPlayer::poll()
{
#ifdef __EMSCRIPTEN__
    if (impl_->pendingTrack >= 0 && webMusicReady(impl_->pendingTrack))
    {
        const int track = impl_->pendingTrack;
        impl_->pendingTrack = -1;
        playMusic(track, impl_->pendingTimes, impl_->pendingFromBeginning);
    }
#endif
}

MIX_Track* AudioPlayer::acquireSfxTrack(MIX_Audio* audio)
{
    if (!audio)
    {
        return nullptr;
    }
    int idx = impl_->sfxNextTrack;
    impl_->sfxNextTrack++;
    if (impl_->sfxNextTrack > 9)
    {
        impl_->sfxNextTrack = 0;
    }
    if (!MIX_SetTrackAudio(impl_->sfxTracks[idx], audio))
    {
        return nullptr;
    }
    return impl_->sfxTracks[idx];
}

// ---- 音频 ----

#ifdef __EMSCRIPTEN__
MIX_Audio* AudioPlayer::loadMusicAudio(int number)
{
    auto path = impl_->appPath + "music/" + std::to_string(number) + ".mp3";
    if (filefunc::fileExist(path))
    {
        return MIX_LoadAudio(nullptr, path.c_str(), false);
    }
    path = impl_->appPath + "music/" + std::to_string(number) + ".mid";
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
    auto soundfont = resolveResource("music/mid.sf2");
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

void AudioPlayer::initialize(std::string appPath, std::string commonPath)
{

    reset();
    impl_->appPath = std::move(appPath);
    impl_->commonPath = std::move(commonPath);
    if (!impl_->initialized) impl_->initialized = MIX_Init();
    if (!impl_->initialized)
    {
        return;
    }
    SDL_AudioSpec spec;
    spec.freq = 22500;
    spec.format = SDL_AUDIO_S16;
    spec.channels = 2;
    impl_->mixer = MIX_CreateMixerDevice(SDL_AUDIO_DEVICE_DEFAULT_PLAYBACK, &spec);
    if (!impl_->mixer) return;
    impl_->musicTrack = MIX_CreateTrack(impl_->mixer);
    for (int i = 0; i < 10; i++)
    {
        impl_->sfxTracks[i] = MIX_CreateTrack(impl_->mixer);
    }
    impl_->sfxNextTrack = 0;

#ifndef __EMSCRIPTEN__
    for (int i = 0; i < (int)impl_->music.size(); i++)
    {
        std::string str = impl_->appPath + "music/" + std::to_string(i) + ".mp3";
        if (filefunc::fileExist(str))
        {
            impl_->music[i] = MIX_LoadAudio(nullptr, str.c_str(), false);
        }
        else
        {
            str = impl_->appPath + "music/" + std::to_string(i) + ".mid";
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
                    std::string sf2 = impl_->appPath + "music/mid.sf2";
                    if (!filefunc::fileExist(sf2))
                    {
                        sf2 = impl_->commonPath + "music/mid.sf2";
                    }
                    SDL_SetStringProperty(id, "SDL_mixer.decoder.fluidsynth.soundfont_path", sf2.c_str());
                    impl_->music[i] = MIX_LoadAudioWithProperties(id);
                    SDL_DestroyProperties(id);
                    // io is closed by MIX_LoadAudioWithProperties due to closeio=true
                }
            }
            else
            {
                impl_->music[i] = nullptr;
            }
        }
    }
    for (int i = 0; i < (int)impl_->eSound.size(); i++)
    {
        std::string str = impl_->appPath + std::format("sound/e{:02d}.wav", i);
        if (filefunc::fileExist(str))
        {
            impl_->eSound[i] = MIX_LoadAudio(nullptr, str.c_str(), false);
        }
        else
        {
            impl_->eSound[i] = nullptr;
        }
    }
    for (int i = 0; i < (int)impl_->aSound.size(); i++)
    {
        std::string str = impl_->appPath + std::format("sound/atk{:02d}.wav", i);
        if (filefunc::fileExist(str))
        {
            impl_->aSound[i] = MIX_LoadAudio(nullptr, str.c_str(), false);
        }
        else
        {
            impl_->aSound[i] = nullptr;
        }
    }
    // 调试: 统计加载数量
    {
        int mc = 0, ec = 0, ac = 0;
        for (int i = 0; i < (int)impl_->music.size(); i++)
        {
            if (impl_->music[i])
            {
                mc++;
            }
        }
        for (int i = 0; i < (int)impl_->eSound.size(); i++)
        {
            if (impl_->eSound[i])
            {
                ec++;
            }
        }
        for (int i = 0; i < (int)impl_->aSound.size(); i++)
        {
            if (impl_->aSound[i])
            {
                ac++;
            }
        }
        fprintf(stderr, "[InitialMusic] loaded: Music=%d/%d  ESound=%d/%d  ASound=%d/%d  gMixer=%p\n",
            mc, (int)impl_->music.size(), ec, (int)impl_->eSound.size(), ac, (int)impl_->aSound.size(), (void*)impl_->mixer);
    }
#endif
}

void AudioPlayer::setVolume(int music, int sound)
{
    impl_->volume = music;
    impl_->soundVolume = sound;

    if (impl_->musicTrack)
    {
        MIX_SetTrackGain(impl_->musicTrack, (float)impl_->volume / 100.0f);
    }
    for (MIX_Track* track : impl_->sfxTracks)
    {
        if (track)
        {
            MIX_SetTrackGain(track, (float)impl_->soundVolume / 100.0f);
        }
    }
}

void AudioPlayer::playMusic(int musicNum, int times, int fromBeginning)
{

    if (!impl_->mixer)
    {
        return;
    }
    if (!impl_->musicTrack)
    {
        return;
    }
    if (musicNum < 0 || musicNum >= (int)impl_->music.size())
    {
        return;
    }
    if (impl_->volume <= 0)
    {
        return;
    }
#ifdef __EMSCRIPTEN__
    if (!webMusicReady(musicNum))
    {
        impl_->pendingTrack = musicNum;
        impl_->pendingTimes = times;
        impl_->pendingFromBeginning = fromBeginning;
        return;
    }
    impl_->pendingTrack = -1;
    if (!impl_->music[musicNum])
    {
        impl_->music[musicNum] = loadMusicAudio(musicNum);
    }
#endif
    if (!impl_->music[musicNum])
    {
        return;
    }
    int loops = (times == -1) ? -1 : 0;
    MIX_StopTrack(impl_->musicTrack, 0);
    MIX_SetTrackAudio(impl_->musicTrack, impl_->music[musicNum]);
    if (fromBeginning == 1)
    {
        MIX_SetTrackPlaybackPosition(impl_->musicTrack, 0);
    }
    MIX_SetTrackGain(impl_->musicTrack, (float)impl_->volume / 100.0f);
    MIX_SetTrackLoops(impl_->musicTrack, loops);
    SDL_PropertiesID id = SDL_CreateProperties();
    SDL_SetNumberProperty(id, MIX_PROP_PLAY_FADE_IN_MILLISECONDS_NUMBER, 50);
    SDL_SetNumberProperty(id, MIX_PROP_PLAY_LOOPS_NUMBER, loops);
    MIX_PlayTrack(impl_->musicTrack, id);
    SDL_DestroyProperties(id);
    impl_->nowMusic = musicNum;
}

void AudioPlayer::playMusic(const char* filename, int times)
{

    if (!impl_->mixer)
    {
        return;
    }
    if (!impl_->musicTrack)
    {
        return;
    }
    if (impl_->volume <= 0)
    {
        return;
    }
    MIX_Audio* audio = MIX_LoadAudio(nullptr, filename, false);
    if (!audio)
    {
        return;
    }
    MIX_StopTrack(impl_->musicTrack, 0);
    MIX_SetTrackAudio(impl_->musicTrack, nullptr);
    impl_->fileMusic = audio;
    MIX_SetTrackAudio(impl_->musicTrack, audio);
    MIX_SetTrackGain(impl_->musicTrack, (float)impl_->volume / 100.0f);
    int loops = (times == -1) ? -1 : 0;
    MIX_SetTrackLoops(impl_->musicTrack, loops);
    SDL_PropertiesID id = SDL_CreateProperties();
    SDL_SetNumberProperty(id, MIX_PROP_PLAY_FADE_IN_MILLISECONDS_NUMBER, 50);
    SDL_SetNumberProperty(id, MIX_PROP_PLAY_LOOPS_NUMBER, loops);
    MIX_PlayTrack(impl_->musicTrack, id);
    SDL_DestroyProperties(id);
}

void AudioPlayer::stopMusic(int fromBeginning)
{
#ifdef __EMSCRIPTEN__
    impl_->pendingTrack = -1;
#endif

    if (impl_->musicTrack)
    {
        MIX_StopTrack(impl_->musicTrack, 0);
        if (fromBeginning == 1)
        {
            MIX_SetTrackPlaybackPosition(impl_->musicTrack, 0);
        }
    }
}

void AudioPlayer::playSound(int soundNum, int times)
{

    if (soundNum < 0 || soundNum >= (int)impl_->eSound.size())
    {
        return;
    }
#ifdef __EMSCRIPTEN__
    if (!impl_->eSound[soundNum])
    {
        auto path = impl_->appPath + std::format("sound/e{:02d}.wav", soundNum);
        impl_->eSound[soundNum] = MIX_LoadAudio(nullptr, path.c_str(), false);
    }
#endif
    if (!impl_->eSound[soundNum])
    {
        return;
    }
    MIX_Track* trk = acquireSfxTrack(impl_->eSound[soundNum]);
    if (trk)
    {
        MIX_SetTrackGain(trk, (float)impl_->soundVolume / 100.0f);
        MIX_PlayTrack(trk, 0);
    }
}

void AudioPlayer::playSound(int soundNum)
{

    playSound(soundNum, 0);
}

void AudioPlayer::playSound(int soundNum, int times, int x, int y, int z)
{

    playSound(soundNum, times);
}

void AudioPlayer::playAttackSound(int soundNum, int times)
{

    if (soundNum < 0 || soundNum >= (int)impl_->aSound.size())
    {
        return;
    }
#ifdef __EMSCRIPTEN__
    if (!impl_->aSound[soundNum])
    {
        auto path = impl_->appPath + std::format("sound/atk{:02d}.wav", soundNum);
        impl_->aSound[soundNum] = MIX_LoadAudio(nullptr, path.c_str(), false);
    }
#endif
    if (!impl_->aSound[soundNum])
    {
        return;
    }
    int loops = (times == -1) ? -1 : 0;
    MIX_Track* trk = acquireSfxTrack(impl_->aSound[soundNum]);
    if (trk)
    {
        MIX_SetTrackGain(trk, (float)impl_->soundVolume / 100.0f);
        MIX_SetTrackLoops(trk, loops);
        MIX_PlayTrack(trk, 0);
    }
}


} // namespace kysppc
