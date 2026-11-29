#include "kys_main.h"
#include "kys_gui_context.h"
#include "INIReader.h"
#include "filefunc.h"

#include <SDL3/SDL.h>

#ifdef _WIN32
#ifndef NOMINMAX
#define NOMINMAX
#endif
#include <windows.h>
#endif

namespace kysppc
{

Game createGame(bool& phoneMode)
{
    std::string appPath;
#ifdef _WIN32
    SetConsoleOutputCP(65001);
#elif defined(__ANDROID__)
    appPath = "/sdcard/kys-pascal/";
    if (!filefunc::fileExist(appPath + "kysmod.ini") && !filefunc::fileExist(appPath + "games.ini"))
    {
        const char* extPath = SDL_GetAndroidExternalStoragePath();
        if (extPath && extPath[0] != '\0')
        {
            appPath = std::string(extPath) + "/";
        }
    }
    SDL_Log("[kys] AppPath=%s", appPath.c_str());
    SDL_SetHint(SDL_HINT_ORIENTATIONS, "LandscapeLeft LandscapeRight");
    phoneMode = true;
#endif

    if (filefunc::fileExist(appPath + "games.ini"))
    {
        INIReaderNormal ini;
        ini.loadFile(appPath + "games.ini");
        int current = ini.getInt("games", "current", 0);
        std::string str = ini.getString("games", std::to_string(current), "yuan:kys-pascal");
        current = str.find("kys");
        str = str.substr(current, 20);
        appPath = appPath + str + '/';
    }
    SDL_Log("[kys] New AppPath=%s", appPath.c_str());
    return Game(appPath.empty() ? "." : appPath, appPath + "../kys-pascal/");
}

[[noreturn]] void requestQuit() { throw GuiExit{}; }

} // namespace kysppc
