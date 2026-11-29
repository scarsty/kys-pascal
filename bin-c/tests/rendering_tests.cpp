#include "kys_presenter.h"
#include "kys_sprite.h"
#include <algorithm>
#include <cstdint>
#include <cstring>
#include <iostream>
#include <span>
#include <stdexcept>
#include <vector>

using namespace kysppc;

void check(bool condition, const char* message)
{
    if (!condition)
    {
        throw std::runtime_error(message);
    }
}
uint32_t pixel(SDL_Surface* s, int x, int y) { return reinterpret_cast<uint32_t*>(static_cast<uint8_t*>(s->pixels) + y * s->pitch)[x]; }
SurfaceHandle surface(int w, int h)
{
    SurfaceHandle s;
    s = SDL_CreateSurface(w, h, SDL_PIXELFORMAT_ARGB8888);
    check(bool(s), "Surface allocation");
    return s;
}
// Test oracle retained from the Pascal decoder's byte-by-byte state machine.
// This does not call decodeSprites or executeSprite.
void reference(std::span<const uint8_t> bytes, SDL_Surface* target, const SpriteDraw& draw)
{
    int16_t header[4];
    std::memcpy(header, bytes.data(), 8);
    if (header[0] <= 1 && header[1] <= 1)
    {
        return;
    }
    size_t cursor = 8;
    int total = 0, pixelDepth = 0, currentDepth = 0;
    for (int iy = 1; iy <= header[1]; ++iy)
    {
        int length = bytes[cursor++], column = 1, state = 0;
        for (int entry = 0; entry < length; ++entry)
        {
            int byte = bytes[cursor++];
            if (state == 0)
            {
                column += byte;
                state = 1;
            }
            else if (state == 1)
            {
                state = 2 + byte;
            }
            else if (state > 2)
            {
                --state;
                int x = column - header[2] + draw.x, y = iy - header[3] + draw.y;
                if (x >= 0 && y >= 0 && x < target->w && y < target->h && x >= draw.clip.x && y >= draw.clip.y && x < draw.clip.x + draw.clip.w && y < draw.clip.y + draw.clip.h)
                {
                    uint8_t rgb[3];
                    for (int c = 0; c < 3; ++c)
                    {
                        rgb[c] = draw.palette[byte * 3 + c] * (4 + draw.shadow);
                    }
                    if (draw.mixAlpha)
                    {
                        for (int c = 0; c < 3; ++c)
                        {
                            rgb[c] = (draw.mixAlpha * (draw.mixColor >> (16 - c * 8) & 255) + (100 - draw.mixAlpha) * rgb[c]) / 100;
                        }
                    }
                    bool occluded = true;
                    if (draw.alpha && draw.blocks)
                    {
                        int bx = x + draw.blockX, by = y + draw.blockY;
                        if (bx >= 0 && bx < draw.blockWidth && by >= 0 && by < draw.blockHeight)
                        {
                            pixelDepth = draw.blocks[bx * draw.blockHeight + by];
                            currentDepth = draw.depth;
                            occluded = pixelDepth >= currentDepth;
                        }
                    }
                    int alpha = occluded ? (draw.alpha < 100 ? draw.alpha : 0) : (draw.alpha >> 8 & 255);
                    if (alpha > 0 && alpha <= 100)
                    {
                        for (int c = 0; c < 3; ++c)
                        {
                            rgb[c] = (alpha * (pixel(target, x, y) >> (16 - c * 8) & 255) + (100 - alpha) * rgb[c]) / 100;
                        }
                    }
                    if (draw.alpha < 100 || pixelDepth <= currentDepth)
                    {
                        auto* row = reinterpret_cast<uint32_t*>(static_cast<uint8_t*>(target->pixels) + y * target->pitch);
                        row[x] = 0xff000000u | rgb[0] << 16 | rgb[1] << 8 | rgb[2];
                        if (draw.totalPixels > 0 && ++total >= draw.totalPixels)
                        {
                            return;
                        }
                    }
                }
                ++column;
                if (state == 2)
                {
                    state = 0;
                }
            }
        }
    }
}
void equal(SDL_Surface* a, SDL_Surface* b)
{
    for (int y = 0; y < a->h; ++y)
    {
        for (int x = 0; x < a->w; ++x)
        {
            check(pixel(a, x, y) == pixel(b, x, y), "Sprite pixels differ from the Pascal reference");
        }
    }
}
void pixelTests()
{
    ResourceHandle<SDL_Palette, SDL_DestroyPalette> palette;
    palette = SDL_CreatePalette(256);
    std::vector<uint8_t> bytes = { 64, 0, 4, 0, 3, 0, 2, 0 };
    for (int row = 0; row < 4; ++row)
    {
        bytes.push_back(66);
        bytes.push_back(0);
        bytes.push_back(64);
        for (int c = 0; c < 64; ++c)
        {
            bytes.push_back(row * 64 + c);
        }
    }
    std::vector<int> offsets = { int(bytes.size()) };
    auto sprites = decodeSprites(offsets, bytes, palette);
    check(sprites[0].surface->format == SDL_PIXELFORMAT_INDEX8, "Decoded sprites use INDEX8");
    check(SDL_GetSurfacePalette(sprites[0].surface) == palette.get(), "Sprites share the renderer palette");
    check(std::count(sprites[0].coverage.begin(), sprites[0].coverage.end(), 1) == 256, "All 256 color indices remain opaque");
    auto actual = surface(72, 12), expected = surface(72, 12);
    SpriteDraw draw;
    draw.sprite = &sprites[0];
    draw.x = 4;
    draw.y = 4;
    draw.clip = { 0, 0, 72, 12 };
    for (int i = 0; i < 768; ++i)
    {
        draw.palette[i] = (i * 13) % 64;
    }
    std::vector<int16_t> blocks(72 * 12);
    for (int x = 0; x < 72; ++x)
    {
        for (int y = 0; y < 12; ++y)
        {
            blocks[x * 12 + y] = x % 3 == 0 ? 100 : 0;
        }
    }
    for (int alpha : { 0, 25, 75, 100, 75 + (30 << 8) })
    {
        for (int shadow : { -2, 0, 2 })
        {
            for (int tint : { 0, 35 })
            {
                for (int budget : { 0, 7 })
                {
                    SDL_FillSurfaceRect(actual, nullptr, 0xff315a72);
                    SDL_FillSurfaceRect(expected, nullptr, 0xff315a72);
                    draw.alpha = alpha;
                    draw.shadow = shadow;
                    draw.mixAlpha = tint;
                    draw.mixColor = 0xffad7145;
                    draw.totalPixels = budget;
                    draw.blocks = blocks.data();
                    draw.blockWidth = 72;
                    draw.blockHeight = 12;
                    draw.depth = 50;
                    executeSprite(draw, actual);
                    reference(bytes, expected, draw);
                    equal(actual, expected);
                }
            }
        }
    }
    draw.blocks = nullptr;
    draw.alpha = 0;
    draw.shadow = 0;
    draw.mixAlpha = 0;
    draw.totalPixels = 0;
    draw.clip = { 10, 4, 11, 2 };
    SDL_FillSurfaceRect(actual, nullptr, 0xff315a72);
    SDL_FillSurfaceRect(expected, nullptr, 0xff315a72);
    executeSprite(draw, actual);
    reference(bytes, expected, draw);
    equal(actual, expected);
    auto changed = draw;
    changed.palette[0] = 63;
    changed.clip = { 0, 0, 72, 12 };
    executeSprite(changed, actual);
    check(pixel(actual, 2, 3) != pixel(expected, 2, 3), "Palette changes recolor an already decoded sprite");
    bool rejected = false;
    try
    {
        decodeSprites(std::vector<int>{ int(bytes.size() + 1) }, bytes, palette);
    } catch (const std::runtime_error&) { rejected = true; }
    check(rejected, "Truncated sprite groups must fail before accessing memory");
    std::vector<uint8_t> gaps = { 4, 0, 2, 0, 0, 0, 0, 0, 4, 1, 2, 0, 255, 0 };
    auto transparent = decodeSprites(std::vector<int>{ int(gaps.size()) }, gaps, palette);
    check(transparent[0].coverage[0] == 0 && transparent[0].coverage[1] == 1 && transparent[0].coverage[2] == 1 && transparent[0].coverage[4] == 0, "Transparent gaps are independent of color 0 and 255");
    Presenter presenter;
    SurfaceHandle screen = surface(72, 12);
    presenter.bindTarget(screen);
    presenter.fill(screen, nullptr, 0xff111111);
    draw.clip = { 0, 0, 72, 12 };
    presenter.sprite(draw, screen);
    auto image = surface(2, 2);
    SDL_FillSurfaceRect(image, nullptr, 0xffff0000);
    SDL_SetSurfaceBlendMode(image, SDL_BLENDMODE_NONE);
    SDL_Rect destination{ 2, 3, 2, 2 };
    presenter.blit(image, nullptr, screen, &destination);
    SDL_SetSurfaceColorMod(image, 0, 255, 0);    // A later mutation must not alter an earlier command.
    check(presenter.commandCount() == 3 && pixel(screen, 2, 3) == 0, "Building commands does not write target pixels");
    presenter.execute(screen);
    check(presenter.commandCount() == 0 && pixel(screen, 2, 3) == 0xffff0000, "Queue order, captured modulation and one-shot execution");
    presenter.execute(screen);
    check(pixel(screen, 2, 3) == 0xffff0000, "Executing an empty queue does not replay a frame");
    const std::vector<uint8_t> pngSignature{ 137, 80, 78, 71, 13, 10, 26, 10 };
    auto raster = decodeSprites(std::vector<int>{ 8 }, pngSignature, palette, [](const char*, int) -> SDL_Surface*
        {
            auto* image = SDL_CreateSurface(2, 2, SDL_PIXELFORMAT_ARGB8888);
            auto* first = static_cast<uint32_t*>(image->pixels);
            first[0] = 0xffff0000;
            first[1] = 0;
            auto* second = reinterpret_cast<uint32_t*>(static_cast<uint8_t*>(image->pixels) + image->pitch);
            second[0] = 0x800000ff;
            second[1] = 0xff00ff00;
            return image;
        });
    check(raster[0].surface->format == SDL_PIXELFORMAT_ARGB8888, "PNG records keep their original color format");
    auto rasterTarget = surface(8, 8);
    SDL_FillSurfaceRect(rasterTarget, nullptr, 0xff204060);
    SpriteDraw rasterDraw;
    rasterDraw.sprite = &raster[0];
    rasterDraw.x = 3;
    rasterDraw.y = 2;
    rasterDraw.clip = { 0, 0, 8, 8 };
    executeSprite(rasterDraw, rasterTarget);
    check(pixel(rasterTarget, 3, 2) == 0xffff0000 && pixel(rasterTarget, 4, 2) == 0xff204060 && pixel(rasterTarget, 4, 3) == 0xff00ff00,
        "PNG placement is zero based and transparent pixels retain the background");
    check(pixel(rasterTarget, 3, 3) == 0xff0f1faf, "PNG alpha blends the original RGB values without palette conversion");
}
int main()
{
    try
    {
        pixelTests();
        std::cout << "Rendering pixel and frame-command checks passed\n";
        return 0;
    } catch (const std::exception& e)
    {
        std::cerr << e.what() << '\n';
        return 1;
    }
}
