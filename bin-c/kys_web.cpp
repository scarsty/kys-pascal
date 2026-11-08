#include "kys_gui_context.h"
#include "kys_web.h"
#include "kys_audio.h"
#include <SDL3/SDL.h>
#include <emscripten.h>

namespace kysppc
{

bool webMusicReady(int track)
{
    return EM_ASM_INT({ return Module.prepareMusic($0) ? 1 : 0; }, track) != 0;
}

// clang-format off
EM_JS(void, BrowserBeginText, (const char* initial), {
    const request = {pending: true, text: null};
    Module.kysTextRequest = request;
    Module.inputText(UTF8ToString(initial)).then(text => {
        request.text = text;
        request.pending = false;
    }, () => { request.pending = false; });
});
EM_JS(int, BrowserPollText, (char* buffer, int capacity), {
    const request = Module.kysTextRequest;
    if (!request || request.pending) return 0;
    Module.kysTextRequest = null;
    if (request.text === null) return -1;
    stringToUTF8(request.text, buffer, capacity);
    return 1;
});
// clang-format on

void webBeginString(const std::string& text)
{
    BrowserBeginText(text.c_str());
}

int webPollString(std::string& text)
{
    char buffer[1024]{ };
    const int result = BrowserPollText(buffer, sizeof(buffer));
    if (result == 1) text = buffer;
    return result;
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
