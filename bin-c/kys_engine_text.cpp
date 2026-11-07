#include "kys_gui_resources.h"
#include "kys_gui_context.h"
#include "kys_frontend.h"

#include "PotConv.h"
#include "SimpleCC.h"
#include "filefunc.h"
#include "kys_draw.h"
#include "kys_text.h"
#include "kys_content_io.h"
#include "kys_assets.h"
#include "kys_engine_draw.h"
#include "kys_gui_utils.h"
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

// ---- 文字编码 ----

// ---- 文字绘制 ----

TTF_Font* GuiRenderer::chineseGlyphFont(uint32_t codepoint)
{
#ifdef __EMSCRIPTEN__
    // A BOM in the opening text has no visible glyph in either font.
    if (codepoint != 0xFEFF && !TTF_FontHasGlyph(gui->chineseFont, codepoint))
    {
        if (!gui->fullChineseFont)
        {
            gui->fullChineseFont = TTF_OpenFont(checkFileName(view, "resource/chinese-full.ttf").c_str(), preferences.chineseFontSize);
        }
        return gui->fullChineseFont;
    }
#endif
    return gui->chineseFont;
}

void GuiRenderer::drawText(const std::string& word, int xPos, int yPos, uint32_t color)
{

    SDL_Surface* sur = gui->surfaces().screen;
    if (!sur || word.empty())
    {
        return;
    }
    initialFonts();
    if (!gui->chineseFont)
    {
        return;
    }
    std::string text = word;
    if (preferences.simple == 1)
    {
        text = conversion.toSimplified(view, text);
    }

    uint8_t r, g, b;
    SDL_GetRGB(color, SDL_GetPixelFormatDetails(sur->format), SDL_GetSurfacePalette(sur), &r, &g, &b);

    for (size_t i = 0; i < text.size();)
    {
        const uint8_t c = text[i];
        const size_t count = c < 128 ? 1 : c < 0xe0 ? 2 :
            c < 0xf0                                ? 3 :
                                                      4;
        if (i + count > text.size())
        {
            break;
        }
        if (c > 32)
        {
            uint32_t codepoint = c & (count == 1 ? 127 : count == 2 ? 31 :
                                         count == 3                 ? 15 :
                                                                      7);
            for (size_t j = 1; j < count; ++j)
            {
                codepoint = (codepoint << 6) | (text[i + j] & 63);
            }
            const auto glyph = text.substr(i, count);
            gui->presenter.glyph(c < 128 ? gui->englishFont.get() : chineseGlyphFont(codepoint), glyph.c_str(), xPos, yPos + (c < 128 ? 2 : 0), { r, g, b, 255 });
        }
        xPos += count >= 3 ? 20 : 10;
        i += count;
    }
}

void GuiRenderer::drawEngText(const std::string& word, int xPos, int yPos, uint32_t color)
{

    drawText(word, xPos, yPos + 2, color);
}

void GuiRenderer::drawShadowText(const std::string& word, int xPos, int yPos, uint32_t color1, uint32_t color2)
{

    drawText(word, xPos + 1, yPos, color2);
    drawText(word, xPos, yPos, color1);
}

void GuiRenderer::drawEngShadowText(const std::string& word, int xPos, int yPos, uint32_t color1, uint32_t color2)
{

    drawShadowText(word, xPos, yPos, color1, color2);
}

void GuiRenderer::drawBig5Text(const char* str, int xPos, int yPos, uint32_t color)
{

    std::string utf8 = cp950toutf8(str);
    drawText(utf8, xPos, yPos, color);
}

void GuiRenderer::drawBig5ShadowText(const char* word, int xPos, int yPos, uint32_t color1, uint32_t color2)
{

    std::string utf8 = cp950toutf8(word);
    drawText(utf8, xPos + 1, yPos, color2);
    drawText(utf8, xPos, yPos, color1);
}

void GuiRenderer::drawTextWithRectNoUpdate(const std::string& word, int x, int y, int w, uint32_t color1, uint32_t color2)
{

    if (w < 0)
    {
        w = drawLength(word) * 10 + 7;
    }
    drawRectangle(gui->surfaces().screen, x, y, w, 28, 0, colColor(0xFF), 50);
    drawShadowText(word, x + 3, y + 3, color1, color2);
}

} // namespace kysppc
