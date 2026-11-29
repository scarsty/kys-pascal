#include "kys_draw.h"
#include "kys_content.h"
#include "kys_gui_renderer.h"
#include "kys_gui_resources.h"

#include <algorithm>
#include <cmath>

namespace kysppc
{

WorldMapOverview::WorldMapOverview(int width, int height)
{
    scale = std::max(0.01f, std::min((width - 32.0f) / 958.0f, (height - 32.0f) / 479.0f));
    originX = width / 2.0f;
    originY = (height - 479 * scale) / 2.0f;
}

TPosition WorldMapOverview::screenPosition(int x, int y) const
{
    return { (int)std::lround(originX + (y - x) * scale),
        (int)std::lround(originY + (x + y) * scale / 2) };
}

TPosition WorldMapOverview::mapPosition(float x, float y) const
{
    float difference = (x - originX) / scale;
    float sum = (y - originY) * 2 / scale;
    return { (int)std::lround((sum - difference) / 2),
        (int)std::lround((sum + difference) / 2) };
}

void WorldMapOverview::draw(GuiRenderer& renderer) const
{
    renderer.ensureMapTiles(MapTiles::World);
    // The overview is a single raster layer. Decode each terrain color once,
    // independently of the full-size sprite's offsets and clipping.
    std::vector<uint32_t> colors(renderer.gui->mSprites.size(), 0);
    auto terrainColor = [&](int num)
    {
        if (num < 0 || num >= int(colors.size()))
        {
            return uint32_t{ 0xff000000 };
        }
        auto& color = colors[num];
        if (color)
        {
            return color;
        }
        color = 0xff000000;
        const auto& sprite = renderer.gui->mSprites[num];
        if (!sprite.surface)
        {
            return color;
        }
        for (size_t i = 0; i < sprite.coverage.size(); ++i)
        {
            if (sprite.coverage[i])
            {
                auto* row = static_cast<uint8_t*>(sprite.surface->pixels) + (i / sprite.surface->w) * sprite.surface->pitch;
                int index = row[i % sprite.surface->w] * 3;
                color |= renderer.gui->aCol[index] * 4 << 16 | renderer.gui->aCol[index + 1] * 4 << 8 | renderer.gui->aCol[index + 2] * 4;
                break;
            }
        }
        return color;
    };
    auto& image = renderer.gui->surfaces().overview;
    if (!image)
    {
        image = SDL_CreateSurface(renderer.screenWidth(), renderer.screenHeight(), SDL_PIXELFORMAT_ARGB8888);
    }
    SDL_FillSurfaceRect(image, nullptr, 0xff000000);
    for (int y = 0; y < image->h; y++)
    {
        auto* row = reinterpret_cast<uint32_t*>(static_cast<uint8_t*>(image->pixels) + y * image->pitch);
        for (int x = 0; x < image->w; x++)
        {
            auto tile = mapPosition((float)x, (float)y);
            if (tile.x >= 0 && tile.x < 480 && tile.y >= 0 && tile.y < 480)
            {
                row[x] = terrainColor(renderer.view.content.earth[tile.x][tile.y] / 2);
            }
        }
    }
    renderer.blit(image, nullptr, renderer.surfaces().screen, nullptr);
}

int calBlock(int x, int y)
{
    return 128 * (x + y) + y;
}

} // namespace kysppc
