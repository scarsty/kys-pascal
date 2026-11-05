#include "kys_gui_context.h"
#include "kys_web.h"
#include "kys_engine.h"
#include <SDL3/SDL.h>
#include <emscripten.h>

namespace kysppc
{

void webLoading(const char* label)
{
    EM_ASM({ Module.beginLoading(UTF8ToString($0)); }, label);
    // Give the browser a paint opportunity before CPU scene preparation.
    emscripten_sleep(20);
}

bool webMusicReady(int track)
{
    return EM_ASM_INT({ return Module.prepareMusic($0) ? 1 : 0; }, track) != 0;
}

void webDeferMusic(GuiResources& gui, int track, int times, int fromBeginning)
{
    gui.pendingTrack = track;
    gui.pendingTimes = times;
    gui.pendingFromBeginning = fromBeginning;
}

void webCancelMusic(GuiResources& gui)
{
    gui.pendingTrack = -1;
}

void webPollMusic(GuiContext& game)
{
    if (game.gui->pendingTrack >= 0 && webMusicReady(game.gui->pendingTrack))
    {
        int track = game.gui->pendingTrack;
        game.gui->pendingTrack = -1;
        playMp3(game, track, game.gui->pendingTimes, game.gui->pendingFromBeginning);
    }
}

// clang-format off
EM_ASYNC_JS(int, BrowserEnterText, (char* buffer, int capacity), {
    const text = await Module.inputText(UTF8ToString(buffer));
    if (text === null)
    {
        return 0;
    }
    stringToUTF8(text, buffer, capacity);
    return 1;
});
// clang-format on

bool webEnterString(std::string& text)
{
    char buffer[1024]{ };
    text.copy(buffer, sizeof(buffer) - 1);
    if (!BrowserEnterText(buffer, sizeof(buffer)))
    {
        return false;
    }
    text = buffer;
    return true;
}

extern "C"
{
EMSCRIPTEN_KEEPALIVE void web_resize(int width, int height)
{
    int count = 0;
    SDL_Window** windows = SDL_GetWindows(&count);
    if (count > 0) SDL_SetWindowSize(windows[0], width, height);
    SDL_free(windows);
}

EMSCRIPTEN_KEEPALIVE void web_back()
{
    SDL_ResetKeyboard();
    SDL_Event key{ };
    key.type = SDL_EVENT_KEY_DOWN;
    key.key.key = SDLK_ESCAPE;
    SDL_PushEvent(&key);
    key.type = SDL_EVENT_KEY_UP;
    SDL_PushEvent(&key);
}

EMSCRIPTEN_KEEPALIVE void web_clear_keys()
{
    SDL_ResetKeyboard();
}
}

} // namespace kysppc
