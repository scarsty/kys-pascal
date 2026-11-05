#pragma once

#include <string>

namespace kysppc
{
class GuiResources;
struct GuiContext;

bool webEnterString(std::string& text);
void webLoading(const char* label);
bool webMusicReady(int track);
void webDeferMusic(GuiResources& gui, int track, int times, int fromBeginning);
void webPollMusic(GuiContext& game);
void webCancelMusic(GuiResources& gui);

} // namespace kysppc
