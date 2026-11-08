#include "kys_campaign.h"
#include "kys_packed_save.h"
#include "kys_content_io.h"
#include "kys_gui_context.h"
#include "kys_gui_resources.h"
#include <algorithm>
#include <chrono>
#include <cstring>
#include <filesystem>
#include <iostream>
#include <numeric>
#include <stdexcept>
#ifdef _WIN32
// Windows types must be declared before PSAPI.
// clang-format off
#include <windows.h>
#include <psapi.h>
// clang-format on
#endif
using namespace kysppc;
namespace kysppc
{
struct GameFixtureAccess
{
    static void restoreWorld(Game& game, PackedCampaign packed) { game.restorePackedCampaign(std::move(packed), true); }
    static GuiRenderer& renderer(GuiSession& session) { return session.render; }
    static GuiMenus& menus(GuiSession& session) { return session.menus; }
    static auto& data(GuiSession& session) { return *session.render.gui; }
    static GuiPreferences& preferences(GuiSession& session) { return session.preferences; }
};
}    //namespace kysppc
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
    GuiDisplayState state;
    {
        GuiLayer parent(state, []
            {
            });
        {
            GuiLayer child(state, []
                {
                });
            check(state.layers.size() == 2, "Nested interfaces retain their parent state");
        }
        check(state.layers.size() == 1, "Closing a child removes only its state");
    }
    check(state.layers.empty(), "Interface state unwinds without retaining drawing history");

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
void terrainInvalidationTests()
{
    Game game;
    GuiSession session(game);
    auto& render = GameFixtureAccess::renderer(session);
    auto& cache = GameFixtureAccess::data(session);
    auto& settings = GameFixtureAccess::preferences(session);
    settings.centerX = settings.centerY = 32;
    settings.expandGround = 0;
    settings.sceneAnimationMode = 2;
    cache.imageWidth = cache.imageHeight = 512;
    cache.blockImg.resize(512 * 512);
    cache.mutex = SDL_CreateMutex();
    cache.palette = SDL_CreatePalette(256);
    cache.surfaces().screen = SDL_CreateSurface(64, 64, SDL_PIXELFORMAT_ARGB8888);
    cache.surfaces().mapGround = SDL_CreateSurface(512, 512, SDL_PIXELFORMAT_ARGB8888);
    cache.sSprites.resize(1);
    cache.wSprites.resize(1);
    render.refreshPalette();
    SceneImage scene;
    scene.scene = 0;
    render.initialScene(scene, 0);
    const size_t visible = 250 * 512 + 20;
    cache.blockImg[0] = cache.blockImg[visible] = 123;
    render.advanceSceneAnimation();
    check(!cache.mapDirty && cache.sceneAnimationDirty && cache.blockImg[visible] == 123,
        "Animation must be collected without rebuilding terrain before drawing");
    render.drawScene(scene);
    check(cache.blockImg[0] == 123 && cache.blockImg[visible] == 0 && !cache.sceneAnimationDirty,
        "An animation-only draw must rebuild only the visible region once");
    cache.blockImg[visible] = 123;
    cache.aCol[0] = 1;
    render.refreshPalette();
    render.advanceSceneAnimation();
    check(cache.mapDirty && cache.sceneAnimationDirty && cache.blockImg[visible] == 123,
        "A palette and animation tick must leave both invalidations pending until drawing");
    render.drawScene(scene);
    check(cache.blockImg[0] == 0 && cache.blockImg[visible] == 0 && !cache.mapDirty && !cache.sceneAnimationDirty,
        "A combined palette and animation draw must complete a single full rebuild");
    BattleSceneImage snapshot;
    snapshot.terrain = std::make_unique<BattleMapImage>();
    check(!cache.surfaces().mapBuildings, "Scene rendering must not allocate the battle building surface");
    render.beginBattlePresentation();
    render.prepareBattleMap(snapshot);
    auto* buildings = cache.surfaces().mapBuildings.get();
    check(buildings && buildings->w == 512 && buildings->h == 512,
        "The first battle map must allocate its building surface at the terrain dimensions");
    cache.blockImg[0] = 123;
    render.prepareBattleMap(snapshot);
    check(cache.blockImg[0] == 123 && cache.surfaces().mapBuildings.get() == buildings,
        "Repeated frames of a snapshot presentation must reuse terrain and its building surface");
    cache.aCol[0] = 2;
    render.refreshPalette();
    render.prepareBattleMap(snapshot);
    check(cache.blockImg[0] == -1, "A palette change must rebuild snapshot terrain");
    cache.blockImg[0] = 123;
    render.endBattlePresentation();
    render.beginBattlePresentation();
    render.prepareBattleMap(snapshot);
    check(cache.blockImg[0] == -1, "The next presentation must prepare its own terrain even if snapshot addresses are reused");
    render.endBattlePresentation();
    check(cache.mapDirty && !cache.battleSnapshotPrepared, "Ending a snapshot presentation must invalidate it for live rendering");
}

void assetTests(const std::filesystem::path& data)
{
    const auto prefix = data.generic_string() + "/";
    auto paletteBytes = readBinaryVector<uint8_t>(prefix + "resource/mmap.col");
    ResourceHandle<SDL_Palette, SDL_DestroyPalette> palette;
    palette = SDL_CreatePalette(256);
    size_t count = 0, rasterCount = 0;
    std::vector<std::pair<std::string, std::string>> groups;
    for (const auto& paths : { std::pair{ "mmap.idx", "mmap.grp" }, { "sdx", "smp" }, { "wdx", "wmp" }, { "eft.idx", "eft.grp" }, { "cloud.idx", "cloud.grp" }, { "hdgrp.idx", "hdgrp.grp" }, { "title.idx", "title.grp" } })
    {
        groups.emplace_back(prefix + "resource/" + paths.first, prefix + "resource/" + paths.second);
    }
    for (const auto& entry : std::filesystem::directory_iterator(data / "fight"))
    {
        if (entry.path().extension() == ".idx")
        {
            auto group = entry.path();
            group.replace_extension(".grp");
            groups.emplace_back(entry.path().string(), group.string());
        }
    }
    for (const auto& paths : groups)
    {
        auto offsets = readBinaryVector<int>(paths.first);
        auto bytes = readBinaryVector<uint8_t>(paths.second);
        auto sprites = decodeSprites(offsets, bytes, palette, loadSurfaceFromMem);
        size_t begin = 0;
        for (size_t i = 0; i < sprites.size(); ++i)
        {
            auto& sprite = sprites[i];
            size_t end = offsets[i];
            if (!sprite.surface)
            {
                begin = end;
                continue;
            }
            if (sprite.surface->format != SDL_PIXELFORMAT_INDEX8)
            {
                SurfaceHandle original;
                original = loadSurfaceFromMem(reinterpret_cast<const char*>(bytes.data() + begin), int(end - begin));
                check(original && original->w == sprite.surface->w && original->h == sprite.surface->h, "PNG dimensions must come from its image header");
                SurfaceHandle converted;
                converted = SDL_ConvertSurface(original, SDL_PIXELFORMAT_ARGB8888);
                equal(converted, sprite.surface);
                begin = end;
                ++rasterCount;
                continue;
            }
            auto actual = surface(sprite.surface->w + 5, sprite.surface->h + 5), expected = surface(actual->w, actual->h);
            SDL_FillSurfaceRect(actual, nullptr, 0xff314159);
            SDL_FillSurfaceRect(expected, nullptr, 0xff314159);
            SpriteDraw draw;
            draw.sprite = &sprite;
            draw.x = sprite.anchorX;
            draw.y = sprite.anchorY;
            draw.clip = { 0, 0, actual->w, actual->h };
            std::copy_n(paletteBytes.begin(), 768, draw.palette.begin());
            executeSprite(draw, actual);
            reference(std::span(bytes).subspan(begin, end - begin), expected, draw);
            try
            {
                equal(actual, expected);
            } catch (...)
            {
                std::cerr << paths.first << " sprite=" << i << " size=" << sprite.surface->w << "x" << sprite.surface->h << "\n";
                throw;
            }
            begin = end;
            ++count;
        }
    }
    std::cout << "Verified " << count << " supplied RLE sprites against Pascal pixels and " << rasterCount << " PNG records against their image decoder\n";
}
void smoke(const std::filesystem::path& data, const std::filesystem::path& checkpoint, const std::filesystem::path& out)
{
    Game game(data);
    check(game.loadSlot(checkpoint.parent_path(), std::stoi(checkpoint.stem().string().substr(1))).accepted, "Smoke checkpoint must load");
    GuiSession session(game);
    auto& menus = GameFixtureAccess::menus(session);
    auto& render = GameFixtureAccess::renderer(session);
    menus.readFiles();
    menus.setModVersion();
    auto& settings = GameFixtureAccess::preferences(session);
    settings.rendererDriverIndex = 2;
    settings.fullscreen = 0;
    settings.cloudAmount = 0;
    SDL_SetHint(SDL_HINT_VIDEO_DRIVER, "dummy");
    render.initializeWindow();
    render.initialScene();
    auto output = surface(1280, 720);
    auto& presenter = GameFixtureAccess::data(session).presenter;
    std::filesystem::create_directories(out);
    render.repaint();
    presenter.execute(output);
    SDL_SaveBMP(output, (out / "scene.bmp").string().c_str());
    auto& resources = GameFixtureAccess::data(session);
    render.refreshPalette();
    check(!resources.mapDirty, "An unchanged palette must not invalidate terrain");
    resources.aCol[0] ^= 1;
    render.refreshPalette();
    check(resources.mapDirty, "A changed palette invalidates derived terrain");
    resources.aCol[0] ^= 1;
    render.refreshPalette();
    render.initialScene();
    {
        int backgrounds = 0, panels = 0;
        auto background = render.background([&]
            {
                ++backgrounds;
                render.drawScene();
            });
        auto panel = render.layer([&]
            {
                ++panels;
                menus.showStatus(0);
            });
        render.updateAllScreen();
        check(backgrounds == 1 && panels == 1 && presenter.commandCount() == 0, "One update composes the current background and visible panel exactly once");
        render.updateAllScreen();
        check(backgrounds == 2 && panels == 2, "A later update rebuilds UI state without replaying commands");
    }
    {
        auto image = render.sceneImage();
        for (auto& object : image.objects)
        {
            if (object[5] > 0)
            {
                object[5] = 0;
                break;
            }
        }
        render.initialScene(image, 1);
        render.drawScene(image);
        presenter.execute(output);
        auto expected = surface(output->w, output->h);
        render.initialScene(image, 0);
        render.drawScene(image);
        presenter.execute(expected);
        equal(output, expected);
        render.initialScene();
    }
    {
        int selected = 1;
        auto parent = render.layer([&]
            {
                menus.showMenu(selected);
            });
        auto child = render.layer([&]
            {
                menus.showStatus(0);
            });
        render.repaint();
        presenter.execute(output);
        SDL_SaveBMP(output, (out / "nested-status.bmp").string().c_str());
    }
    auto benchmark = [&](const char* name)
    {
        std::vector<double> frames;
        const auto cpu = std::clock();
        const auto begin = std::chrono::steady_clock::now();
        for (int i = 0; i < 120; ++i)
        {
            auto start = std::chrono::steady_clock::now();
            render.repaint();
            render.updateAllScreen();
            frames.push_back(std::chrono::duration<double, std::milli>(std::chrono::steady_clock::now() - start).count());
        }
        auto elapsed = std::chrono::duration<double>(std::chrono::steady_clock::now() - begin).count();
        std::sort(frames.begin(), frames.end());
        std::cout << "120 full " << name << " redraws: median_ms=" << frames[60] << " p95_ms=" << frames[114] << " wall_s=" << elapsed << " cpu_s=" << double(std::clock() - cpu) / CLOCKS_PER_SEC << " output_texture_bytes=" << 1280 * 720 * 4 << "\n";
    };
    benchmark("scene");
    auto world = readPackedCampaign(game.view().content, game.view().campaign.view(), checkpoint.parent_path(), std::stoi(checkpoint.stem().string().substr(1)));
    world.position.savedSceneIndex = 0;
    GameFixtureAccess::restoreWorld(game, std::move(world));
    render.invalidateMap();
    render.repaint();
    presenter.execute(output);
    SDL_SaveBMP(output, (out / "world.bmp").string().c_str());
    benchmark("world");
    check(game.beginAction(BeginBattleAction{ 0, 0 }).accepted, "Battle benchmark must begin");
    bool started = false;
    bool ready = false;
    for (int step = 0; step < 200 && !ready; ++step)
    {
        auto pending = game.pendingDecision();
        if (const auto* roster = std::get_if<BattleRosterDecision>(&pending))
        {
            int mask = 0;
            for (const auto& entry : roster->entries)
            {
                mask |= 1 << entry.slot;
            }
            check(game.beginAction(AnswerBattleRoster{ roster->id, mask }).accepted, "Battle roster fixture must accept");
        }
        auto advance = game.advanceAutomatic({ 1 });
        for (const auto& event : advance.events)
        {
            if (const auto* battle = std::get_if<BattleStartedEvent>(&event))
            {
                render.prepareBattleMap(battle->scene);
                render.prepareBattleAssets(*battle);
                started = true;
            }
        }
        ready = started && std::holds_alternative<BattleCommandDecision>(game.pendingDecision());
    }
    check(ready, "Battle benchmark must reach the first player's turn and camera");
    render.repaint();
    presenter.execute(output);
    SDL_SaveBMP(output, (out / "battle.bmp").string().c_str());
    benchmark("battle");
    size_t spriteBytes = 0;
    auto countSprites = [&](const SpriteGroup& sprites)
    {
        for (const auto& sprite : sprites)
        {
            if (sprite.surface)
            {
                spriteBytes += size_t(sprite.surface->pitch) * sprite.surface->h + sprite.coverage.size();
            }
        }
    };
    for (const auto* sprites : { &resources.mSprites, &resources.sSprites, &resources.wSprites, &resources.eSprites, &resources.hSprites, &resources.cSprites, &resources.titleSprites })
    {
        countSprites(*sprites);
    }
    for (const auto& sprites : resources.fSprites)
    {
        countSprites(sprites);
    }
    std::cout << "decoded_sprite_bytes=" << spriteBytes << " terrain_bytes=" << size_t(resources.surfaces().mapGround->pitch) * resources.surfaces().mapGround->h + size_t(resources.surfaces().mapBuildings->pitch) * resources.surfaces().mapBuildings->h << " depth_bytes=" << resources.blockImg.size() * sizeof(int16_t) << "\n";
#ifdef _WIN32
    PROCESS_MEMORY_COUNTERS memory{ };
    GetProcessMemoryInfo(GetCurrentProcess(), &memory, sizeof(memory));
    std::cout << "peak_working_set_bytes=" << memory.PeakWorkingSetSize << " working_set_bytes=" << memory.WorkingSetSize << "\n";
#endif
}
int main(int argc, char** argv)
{
    try
    {
        pixelTests();
        terrainInvalidationTests();
        if (argc >= 2)
        {
            assetTests(argv[1]);
        }
        if (argc >= 4)
        {
            smoke(argv[1], argv[2], argv[3]);
        }
        std::cout << "Rendering regressions passed\n";
        return 0;
    } catch (const std::exception& e)
    {
        std::cerr << e.what() << '\n';
        return 1;
    }
}
