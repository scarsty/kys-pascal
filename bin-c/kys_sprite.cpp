#include "kys_sprite.h"
#include <algorithm>
#include <cmath>
#include <cstring>
#include <stdexcept>

namespace kysppc
{
SpriteGroup decodeSprites(std::span<const int> offsets, std::span<const uint8_t> bytes, SDL_Palette* palette, SDL_Surface* (*loadRaster)(const char*, int))
{
    SpriteGroup result(offsets.size());
    size_t begin = 0;
    for (size_t number = 0; number < offsets.size(); ++number)
    {
        const int endWord = offsets[number];
        if (endWord < 0 || static_cast<size_t>(endWord) < begin || static_cast<size_t>(endWord) > bytes.size())
        {
            throw std::runtime_error("Invalid sprite group offset");
        }
        const size_t end = endWord;
        auto& sprite = result[number];
        if (end == begin)
        {
            continue;
        }
        // PNG records stay PNG images. Only RLE records use the indexed palette.
        if (end - begin >= 8 && std::memcmp(bytes.data() + begin, "\x89PNG\r\n\x1a\n", 8) == 0)
        {
            if (!loadRaster)
            {
                throw std::runtime_error("PNG sprite needs an image decoder");
            }
            SurfaceHandle source;
            source = loadRaster(reinterpret_cast<const char*>(bytes.data() + begin), int(end - begin));
            if (!source)
            {
                throw std::runtime_error(SDL_GetError());
            }
            sprite.surface = SDL_ConvertSurface(source, SDL_PIXELFORMAT_ARGB8888);
            if (!sprite.surface)
            {
                throw std::runtime_error(SDL_GetError());
            }
            sprite.coverage.resize(size_t(sprite.surface->w) * sprite.surface->h);
            for (int y = 0; y < sprite.surface->h; ++y)
            {
                const auto* row = reinterpret_cast<const uint32_t*>(static_cast<const uint8_t*>(sprite.surface->pixels) + y * sprite.surface->pitch);
                for (int x = 0; x < sprite.surface->w; ++x)
                {
                    sprite.coverage[y * sprite.surface->w + x] = (row[x] >> 24) != 0;
                }
            }
            begin = end;
            continue;
        }
        if (end - begin < 8)
        {
            throw std::runtime_error("Truncated sprite header");
        }
        int16_t header[4];
        std::memcpy(header, bytes.data() + begin, sizeof(header));
        const int width = header[0], height = header[1];
        sprite.anchorX = header[2];
        sprite.anchorY = header[3];
        size_t cursor = begin + 8;
        begin = end;
        if (width <= 0 || height <= 0)
        {
            continue;
        }
        sprite.surface = SDL_CreateSurface(width, height, SDL_PIXELFORMAT_INDEX8);
        if (!sprite.surface || !SDL_SetSurfacePalette(sprite.surface, palette))
        {
            throw std::runtime_error(SDL_GetError());
        }
        SDL_FillSurfaceRect(sprite.surface, nullptr, 0);
        sprite.coverage.resize(static_cast<size_t>(width) * height);
        for (int y = 0; y < height; ++y)
        {
            if (cursor >= end)
            {
                throw std::runtime_error("Truncated sprite row");
            }
            const size_t next = cursor + 1 + bytes[cursor];
            ++cursor;
            if (next > end)
            {
                throw std::runtime_error("Truncated sprite runs");
            }
            int x = 0;
            while (cursor < next)
            {
                x += bytes[cursor++];
                // Some legacy rows finish with a transparent skip.
                if (cursor == next)
                {
                    break;
                }
                const int count = bytes[cursor++];
                if (cursor + count > next || x + count > width)
                {
                    throw std::runtime_error("Invalid sprite run");
                }
                if (count == 0)
                {
                    cursor = next;
                    break;
                }
                auto* row = static_cast<uint8_t*>(sprite.surface->pixels) + y * sprite.surface->pitch;
                std::memcpy(row + x, bytes.data() + cursor, count);
                std::fill_n(sprite.coverage.begin() + y * width + x, count, 1);
                cursor += count;
                x += count;
            }
        }
    }
    return result;
}

void executeSprite(const SpriteDraw& draw, SDL_Surface* target, float sx, float sy)
{
    if (!draw.sprite || !draw.sprite->surface || !target)
    {
        return;
    }
    const auto& sprite = *draw.sprite;
    const int width = sprite.surface->w, height = sprite.surface->h;
    const bool indexed = sprite.surface->format == SDL_PIXELFORMAT_INDEX8;
    if (indexed && width <= 1 && height <= 1)
    {
        return;
    }
    const int left = draw.x - sprite.anchorX + (indexed ? 1 : 0), top = draw.y - sprite.anchorY + (indexed ? 1 : 0);
    SDL_Rect clip;
    SDL_GetSurfaceClipRect(target, &clip);
    SDL_Rect requested{ int(std::round(draw.clip.x * sx)), int(std::round(draw.clip.y * sy)),
        int(std::round((draw.clip.x + draw.clip.w) * sx)) - int(std::round(draw.clip.x * sx)),
        int(std::round((draw.clip.y + draw.clip.h) * sy)) - int(std::round(draw.clip.y * sy)) };
    if (!SDL_GetRectIntersection(&clip, &requested, &clip))
    {
        return;
    }
    const int x0 = std::max(0, int(std::floor(clip.x / sx)) - left);
    const int y0 = std::max(0, int(std::floor(clip.y / sy)) - top);
    const int x1 = std::min(width, int(std::ceil((clip.x + clip.w) / sx)) - left);
    const int y1 = std::min(height, int(std::ceil((clip.y + clip.h) / sy)) - top);
    int total = 0;
    for (int iy = y0; iy < y1; ++iy)
    {
        const auto* indices = static_cast<const uint8_t*>(sprite.surface->pixels) + iy * sprite.surface->pitch;
        for (int ix = x0; ix < x1; ++ix)
        {
            if (!sprite.coverage[iy * width + ix])
            {
                continue;
            }
            const int x = left + ix, y = top + iy;
            int depth = 0;
            if (draw.blocks)
            {
                const int bx = x + draw.blockX, by = y + draw.blockY;
                if (bx >= 0 && bx < draw.blockWidth && by >= 0 && by < draw.blockHeight)
                {
                    depth = draw.blocks[bx * draw.blockHeight + by];
                }
            }
            if (!draw.terrain && draw.alpha >= 100 && depth > draw.depth)
            {
                continue;
            }
            const int index = indexed ? indices[ix] * 3 : 0;
            const uint32_t raster = indexed ? 0 : reinterpret_cast<const uint32_t*>(indices)[ix];
            const int opacity = indexed ? 255 : raster >> 24;
            uint8_t r = indexed ? draw.palette[index] * (4 + draw.shadow) : (raster >> 16 & 255) * (4 + draw.shadow) / 4;
            uint8_t g = indexed ? draw.palette[index + 1] * (4 + draw.shadow) : (raster >> 8 & 255) * (4 + draw.shadow) / 4;
            uint8_t b = indexed ? draw.palette[index + 2] * (4 + draw.shadow) : (raster & 255) * (4 + draw.shadow) / 4;
            if (!draw.terrain && draw.mixAlpha)
            {
                r = (draw.mixAlpha * ((draw.mixColor >> 16) & 255) + (100 - draw.mixAlpha) * r) / 100;
                g = (draw.mixAlpha * ((draw.mixColor >> 8) & 255) + (100 - draw.mixAlpha) * g) / 100;
                b = (draw.mixAlpha * (draw.mixColor & 255) + (100 - draw.mixAlpha) * b) / 100;
            }
            const bool occluded = !draw.blocks || depth >= draw.depth;
            const int alpha = draw.terrain ? 0 : occluded ? (draw.alpha < 100 ? draw.alpha : 0) :
                                                            ((draw.alpha >> 8) & 255);
            for (int yy = std::max(clip.y, int(std::round(y * sy))); yy < std::min(clip.y + clip.h, int(std::round((y + 1) * sy))); ++yy)
            {
                auto* row = reinterpret_cast<uint32_t*>(static_cast<uint8_t*>(target->pixels) + yy * target->pitch);
                for (int xx = std::max(clip.x, int(std::round(x * sx))); xx < std::min(clip.x + clip.w, int(std::round((x + 1) * sx))); ++xx)
                {
                    uint32_t color = 0xff000000u | (r << 16) | (g << 8) | b;
                    if (alpha > 0 && alpha <= 100)
                    {
                        const uint32_t old = row[xx];
                        color = 0xff000000u | (((alpha * ((old >> 16) & 255) + (100 - alpha) * r) / 100) << 16)
                            | (((alpha * ((old >> 8) & 255) + (100 - alpha) * g) / 100) << 8)
                            | ((alpha * (old & 255) + (100 - alpha) * b) / 100);
                    }
                    if (opacity < 255)
                    {
                        uint32_t blended = 0xff000000u;
                        for (int shift : { 0, 8, 16 })
                        {
                            blended |= (((color >> shift & 255) * opacity + (row[xx] >> shift & 255) * (255 - opacity)) / 255) << shift;
                        }
                        color = blended;
                    }
                    row[xx] = color;
                }
            }
            if (draw.terrain && draw.blocks && x >= 0 && x < draw.blockWidth && y >= 0 && y < draw.blockHeight)
            {
                const_cast<int16_t*>(draw.blocks)[x * draw.blockHeight + y] = draw.depth;
            }
            if (draw.totalPixels > 0 && ++total >= draw.totalPixels)
            {
                return;
            }
        }
    }
}
}    //namespace kysppc
