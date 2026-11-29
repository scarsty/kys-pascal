#pragma once
#include <cstddef>
#include <memory>
#include <string>

struct MIX_Audio;
struct MIX_Track;

namespace kysppc
{
// A session owns initialization, clips, mixer/tracks and playback scheduling.
// Resource paths are supplied explicitly; audio has no gameplay/GUI context.
class AudioPlayer
{
public:
    AudioPlayer();
    ~AudioPlayer();
    AudioPlayer(const AudioPlayer&) = delete;
    AudioPlayer& operator=(const AudioPlayer&) = delete;
    void configure(size_t music, size_t effects, size_t attacks);
    void initialize(std::string appPath, std::string commonPath);
    void playMusic(int track, int times, int fromBeginning = 1);
    void playMusic(const char* filename, int times);
    void stopMusic(int fromBeginning = 1);
    void playSound(int sound, int times);
    void playSound(int sound);
    void playSound(int sound, int times, int x, int y, int z);
    void playAttackSound(int sound, int times);
    void setVolume(int music, int sound);
    void reset();
    void poll();
    int currentMusic() const;
    bool available() const;
    size_t musicCount() const;
    size_t soundCount() const;
private:
    struct Impl;
    std::unique_ptr<Impl> impl_;
    MIX_Track* acquireSfxTrack(MIX_Audio* audio);
    MIX_Audio* loadMusicAudio(int number);
    std::string resolveResource(const char* name) const;
};
} // namespace kysppc
