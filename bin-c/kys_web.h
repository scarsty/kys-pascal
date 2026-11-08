#pragma once

#include <string>

namespace kysppc
{

void webBeginString(const std::string& text);
int webPollString(std::string& text);
bool webMusicReady(int track);

} // namespace kysppc
