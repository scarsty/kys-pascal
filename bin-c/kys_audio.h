#pragma once
#include <cstdint>
#include <SDL3/SDL.h>
#include <string>

namespace kysppc
{
struct GuiContext;
class GuiResources;
struct TPosition;
struct TBuildInfo;
// 音频
void initialMusic(GuiContext& game);
void applyAudioVolume(GuiContext& game);
void playMp3(GuiContext& game, int musicNum, int times, int fromBeginning = 1);
void playMp3(GuiContext& game, const char* filename, int times);
void stopMp3(GuiContext& game, int fromBeginning = 1);
void playSound(GuiContext& game, int soundNum, int times);
void playSound(GuiContext& game, int soundNum);
void playSound(GuiContext& game, int soundNum, int times, int x, int y, int z);
void playSoundA(GuiContext& game, int soundNum, int times);


} // namespace kysppc
