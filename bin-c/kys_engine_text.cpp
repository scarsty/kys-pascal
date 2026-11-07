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
#include "kys_engine_text.h"
#include "kys_gui_platform.h"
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
    auto& game = *this;
#ifdef __EMSCRIPTEN__
    // A BOM in the opening text has no visible glyph in either font.
    if (codepoint != 0xFEFF && !TTF_FontHasGlyph(game.gui->chineseFont, codepoint))
    {
        if (!game.gui->fullChineseFont)
        {
            game.gui->fullChineseFont = TTF_OpenFont(checkFileName(game.view, "resource/chinese-full.ttf").c_str(), game.gui->chineseFontSize);
        }
        return game.gui->fullChineseFont;
    }
#endif
    return game.gui->chineseFont;
}

void GuiRenderer::drawText(const std::string& word, int xPos, int yPos, uint32_t color)
{
    auto& game = *this;

    SDL_Surface* sur = game.gui->surfaces().screen;
    if (!sur || word.empty())
    {
        return;
    }
    initialFonts();
    if (!game.gui->chineseFont)
    {
        return;
    }
    std::string text = word;
    if (game.gui->simple == 1)
    {
        text = game.conversion.toSimplified(game.view, text);
    }

    uint8_t r, g, b;
    SDL_GetRGB(color, SDL_GetPixelFormatDetails(sur->format), SDL_GetSurfacePalette(sur), &r, &g, &b);

    int len = (int)text.size();
    int i = 0;
    while (i < len)
    {
        uint8_t c = (uint8_t)text[i];

        if (c > 32 && c < 128)
        {
            // ASCII字符 - 使用EnglishFont
            int k = c;
            SDL_Surface* glyph = game.gui->surfaces().glyphSurfaces.get(k);
            if (!glyph)
            {
                SDL_Color white = { 255, 255, 255, 255 };
                char buf[2] = { (char)c, 0 };
                glyph = TTF_RenderText_Blended(game.gui->englishFont, buf, 1, white);
                if (glyph)
                {
                    game.gui->surfaces().glyphSurfaces.set(k, glyph);
                }
            }
            if (glyph)
            {
                SDL_SetSurfaceColorMod(glyph, r, g, b);
                SDL_SetSurfaceBlendMode(glyph, SDL_BLENDMODE_BLEND);
                SDL_SetSurfaceAlphaMod(glyph, 255);
                SDL_Rect dst;
                dst.x = xPos;
                dst.y = yPos + 2;
                char bytes[2] = { text[i], 0 };
                game.gui->presenter.glyph(game.gui->englishFont, bytes, dst.x, dst.y, { r, g, b, 255 });
                SDL_BlitSurface(glyph, nullptr, sur, &dst);
            }
            xPos += 10;
            i += 1;
        }
        else if (c >= 0xC0 && c < 0xE0 && i + 1 < len)
        {
            // 2字节UTF-8
            int k = (uint8_t)text[i] + 256 * (uint8_t)text[i + 1];
            SDL_Surface* glyph = game.gui->surfaces().glyphSurfaces.get(k);
            if (!glyph)
            {
                SDL_Color white = { 255, 255, 255, 255 };
                char buf[3] = { text[i], text[i + 1], 0 };
                uint32_t codepoint = ((c & 31) << 6) | ((uint8_t)text[i + 1] & 63);
                glyph = TTF_RenderText_Blended(chineseGlyphFont(codepoint), buf, 2, white);
                if (glyph)
                {
                    game.gui->surfaces().glyphSurfaces.set(k, glyph);
                }
            }
            if (glyph)
            {
                SDL_SetSurfaceColorMod(glyph, r, g, b);
                SDL_SetSurfaceBlendMode(glyph, SDL_BLENDMODE_BLEND);
                SDL_SetSurfaceAlphaMod(glyph, 255);
                SDL_Rect dst;
                dst.x = xPos;
                dst.y = yPos;
                char bytes[3] = { text[i], text[i + 1], 0 };
                uint32_t codepoint = ((c & 31) << 6) | ((uint8_t)text[i + 1] & 63);
                game.gui->presenter.glyph(chineseGlyphFont(codepoint), bytes, dst.x, dst.y, { r, g, b, 255 });
                SDL_BlitSurface(glyph, nullptr, sur, &dst);
            }
            xPos += 10;
            i += 2;
        }
        else if (c >= 0xE0 && i + 2 < len)
        {
            // 3字节UTF-8 (CJK等)
            int k = (uint8_t)text[i] + 256 * (uint8_t)text[i + 1] + 65536 * (uint8_t)text[i + 2];
            SDL_Surface* glyph = game.gui->surfaces().glyphSurfaces.get(k);
            if (!glyph)
            {
                SDL_Color white = { 255, 255, 255, 255 };
                char buf[4] = { text[i], text[i + 1], text[i + 2], 0 };
                uint32_t codepoint = ((c & 15) << 12) | (((uint8_t)text[i + 1] & 63) << 6) | ((uint8_t)text[i + 2] & 63);
                glyph = TTF_RenderText_Blended(chineseGlyphFont(codepoint), buf, 3, white);
                if (glyph)
                {
                    game.gui->surfaces().glyphSurfaces.set(k, glyph);
                }
            }
            if (glyph)
            {
                SDL_SetSurfaceColorMod(glyph, r, g, b);
                SDL_SetSurfaceBlendMode(glyph, SDL_BLENDMODE_BLEND);
                SDL_SetSurfaceAlphaMod(glyph, 255);
                SDL_Rect dst;
                dst.x = xPos;
                dst.y = yPos;
                char bytes[4] = { text[i], text[i + 1], text[i + 2], 0 };
                uint32_t codepoint = ((c & 15) << 12) | (((uint8_t)text[i + 1] & 63) << 6) | ((uint8_t)text[i + 2] & 63);
                game.gui->presenter.glyph(chineseGlyphFont(codepoint), bytes, dst.x, dst.y, { r, g, b, 255 });
                SDL_BlitSurface(glyph, nullptr, sur, &dst);
            }
            xPos += 20;
            i += 3;
        }
        else
        {
            // 空格或控制字符, 仅前进
            xPos += 10;
            i += 1;
        }
    }
}

void GuiRenderer::drawEngText(const std::string& word, int xPos, int yPos, uint32_t color)
{
    auto& game = *this;

    drawText(word, xPos, yPos + 2, color);
}

void GuiRenderer::drawShadowText(const std::string& word, int xPos, int yPos, uint32_t color1, uint32_t color2)
{
    auto& game = *this;

    drawText(word, xPos + 1, yPos, color2);
    drawText(word, xPos, yPos, color1);
}

void GuiRenderer::drawEngShadowText(const std::string& word, int xPos, int yPos, uint32_t color1, uint32_t color2)
{
    auto& game = *this;

    drawShadowText(word, xPos, yPos, color1, color2);
}

void GuiRenderer::drawBig5Text(const char* str, int xPos, int yPos, uint32_t color)
{
    auto& game = *this;

    std::string utf8 = cp950toutf8(str);
    drawText(utf8, xPos, yPos, color);
}

void GuiRenderer::drawBig5ShadowText(const char* word, int xPos, int yPos, uint32_t color1, uint32_t color2)
{
    auto& game = *this;

    std::string utf8 = cp950toutf8(word);
    drawText(utf8, xPos + 1, yPos, color2);
    drawText(utf8, xPos, yPos, color1);
}

void GuiRenderer::drawTextWithRect(const std::string& word, int x, int y, int w, uint32_t color1, uint32_t color2)
{
    auto& game = *this;

    if (w < 0)
    {
        w = drawLength(word) * 10 + 7;
    }
    drawRectangle(game.gui->surfaces().screen, x, y, w, 28, 0, colColor(0xFF), 50);
    drawShadowText(word, x + 3, y + 3, color1, color2);
    updateScreen(game.gui->surfaces().screen, x, y, w + 1, 29);
}

void GuiRenderer::drawTextWithRectNoUpdate(const std::string& word, int x, int y, int w, uint32_t color1, uint32_t color2)
{
    auto& game = *this;

    if (w < 0)
    {
        w = drawLength(word) * 10 + 7;
    }
    drawRectangle(game.gui->surfaces().screen, x, y, w, 28, 0, colColor(0xFF), 50);
    drawShadowText(word, x + 3, y + 3, color1, color2);
}


} // namespace kysppc
