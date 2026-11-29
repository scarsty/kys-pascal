#include "kys_gui_context.h"
#include "kys_assets.h"
#include "kys_draw.h"
#include "kys_frontend.h"
#include "kys_gui_resources.h"
#include "kys_gui_utils.h"
#include "kys_main.h"
#include "kys_save.h"

#include <algorithm>
#include <cstdio>
#include <cstring>
#include <format>

#ifdef __EMSCRIPTEN__
#include <emscripten.h>
#endif

namespace kysppc
{

GuiSession::GuiSession(Game& game) : view(game.view()), owner(game)
{
    callbacks.driveGuiGameOperation = [this] { return driveGuiGameOperation(); };
    callbacks.driveGuiGameStep = [this] { return driveGuiGameStep(); };
    callbacks.playGuiGameEvents = [this] { return playGuiGameEvents(); };
    callbacks.resetPresentation = [this] { resetPresentation(); };
    callbacks.playScreenFade = [this](bool out) { return playScreenFade(out); };
    callbacks.showSceneName = [this](int scene) { return exploration.showSceneName(scene); };
    callbacks.walkInScene = [this] { return exploration.walkInScene(); };
    callbacks.useGuiItem = [this](int item) { return useGuiItem(item); };
    callbacks.useGuiPartySkill = [this](PartySkill skill) { return useGuiPartySkill(skill); };
    input.setQuitHandler([this] { return menus.quitConfirm(); });
    input.tasks().setFrameHandler([this] { frame(); });
}

void GuiSession::frame()
{
    const auto now = SDL_GetTicks();
    const int location = view.state.control.location;
    // Decorative time keeps moving while gameplay waits in a modal. Scripted
    // backgrounds own their snapshots and must retain control of their frames.
    if ((location == 0 || location == 1) && !display.background)
    {
        if (now >= nextPalette)
        {
            if (location == 1 && preferences.sceneAnimationMode > 0) render.advanceSceneAnimation();
            else render.changeCol();
            nextPalette = now + 200;
            render.requestFrame();
        }
        if (location == 0 && preferences.worldAnimationEnabled > 0 && now >= nextCloud)
        {
            render.advanceClouds();
            nextCloud = now + 40;
            render.requestFrame();
        }
    }
    render.presentFrame();
}

void GuiSession::start(bool phoneMode)
{
    initialize(phoneMode);
    startFlow(start());
}

void GuiSession::initialize(bool phoneMode)
{
#ifndef __EMSCRIPTEN__
    SDL_SetHint(SDL_HINT_MAIN_CALLBACK_RATE, "60");
#endif
    preferences.cellPhone = phoneMode ? 1 : 0;

    menus.readFiles();
    menus.setModVersion();

    // 初始化 TTF
    render.initializeWindow();

    audio.setVolume(preferences.volume, preferences.soundVolume);
    audio.initialize(view.content.appPath, view.content.appPathCommon);

}

// ---- 游戏开始画面 ----

UiTask<void> GuiSession::start()
{
    audio.playMusic(preferences.startMusic, -1);
    owner.beginAction(ReturnToTitleAction{});

    render.requestFrame();

    preferences.beginTime = visualRandom() % 1440;
    preferences.nowTime = preferences.beginTime;
    animation.mainMapStep = 0;
    preferences.fullscreen = 0;
    for (int i = 0; i < preferences.cloudAmount; i++)
    {
        render.cloudCreate(i);
    }

    int x = preferences.titlePosition.x, y = preferences.titlePosition.y;
    int menu = 0;
    auto paintTitle = [&]
    {
        if (view.state.control.location == 3)
        {
            render.drawTitlePic(0, x, y);
            render.drawTitlePic(menu + 1, x, y + menu * 20);
        }
    };
    auto titleLayer = render.layer(paintTitle);

    render.requestFrame();

#ifdef __EMSCRIPTEN__
    EM_ASM({ Module.gameReady($0, $1); }, render.screenWidth(), render.screenHeight());
#endif
    bool selected = false;
    const UiBindings controls{.navigation = UiNavigation::Release};
    while (auto action = co_await input.nextAction(controls))
    {
        switch (action->kind)
        {
        case UiActionKind::Navigate:
            menu = (menu + action->dy + 3) % 3;
            render.requestFrame();
            break;
        case UiActionKind::Confirm:
            if (!action->fromPointer()) selected = true;
            else if (action->x > x && action->x < x + 80 && action->y > y && action->y < y + 60)
            {
                selected = true;
                menu = (int(action->y) - y) / 20;
            }
            break;
        case UiActionKind::PointerMove:
            if (action->x > x && action->x < x + 80 && action->y > y && action->y < y + 60)
            {
                int hovered = (int(action->y) - y) / 20;
                if (hovered != menu) { menu = hovered; render.requestFrame(); }
            }
            break;
        default: break;
        }
        if (selected)
        {
            switch (menu)
            {
            case 2: co_return;
            case 1:
                if (co_await menus.menuLoadAtBeginning() >= 0)
                {
                    titleLayer.hide();
                    if (view.state.control.location == 1) co_await exploration.walkInScene();
                    co_await exploration.walk();
                }
                break;
            case 0:
                titleLayer.hide();
                if (co_await startNewGame())
                {
                    if (view.state.control.location == 1) co_await exploration.walkInScene();
                    co_await exploration.walk();
                }
                break;
            }
            owner.beginAction(ReturnToTitleAction{});
            titleLayer.show(paintTitle);
            render.requestFrame();
            selected = false;
        }
    }
    co_return;
}

// Show explicit actions so both keyboard and touch users can finish character creation.
UiTask<bool> GuiSession::acceptStartingStats(bool fixed)
{
    const int width = 170, height = 30, gap = 16;
    const int y = render.screenHeight() - height - 10;
    const int left = (render.screenWidth() - (fixed ? width : 2 * width + gap)) / 2;
    auto hit = [&](float px, float py)
    {
        if (py < y || py >= y + height) return -1;
        if (px >= left && px < left + width) return fixed ? 1 : 0;
        if (!fixed && px >= left + width + gap && px < left + 2 * width + gap) return 1;
        return -1;
    };
    int mouseX, mouseY;
    input.getMouseState(mouseX, mouseY);
    int hovered = hit(mouseX, mouseY);
    auto button = [&](int x, int index, const std::string& label)
    {
        const bool active = hovered == index;
        render.drawRectangle(render.surfaces().screen, x, y, width, height, 0,
            render.colColor(active ? 0x64 : 0xFF), 50);
        render.drawShadowText(label, x + 10, y + 5,
            render.colColor(active ? 0x64 : 0x05), render.colColor(active ? 0x66 : 0x07));
    };
    auto buttonLayer = render.layer([&]
        {
            if (!fixed)
                button(left, 0, "重抽（空格）");
            button(fixed ? left : left + width + gap, 1, "確定（回車）");
        });
    render.requestFrame();
    const UiBindings controls{.space = UiActionKind::Reroll, .secondary = UiActionKind::None};
    while (auto action = co_await input.nextAction(controls))
    {
        switch (action->kind)
        {
        case UiActionKind::Cancel: co_return true;
        case UiActionKind::Reroll:
            if (!fixed) co_return false;
            break;
        case UiActionKind::Confirm:
            if (!action->fromPointer()) co_return true;
            if (int index = hit(action->x, action->y); index >= 0) co_return index == 1;
            break;
        case UiActionKind::PointerMove:
        {
            int index = hit(action->x, action->y);
            if (index != hovered)
            {
                hovered = index;
                render.requestFrame();
            }
            break;
        }
        default: break;
        }
    }
    co_return true;
}

// The GUI collects local input, submits complete commands and plays returned output.
// Character generation and scene entry progress only through owned stages.
UiTask<void> GuiSession::driveGuiGameOperation()
{
    while (hasAutomaticWork(view.state) || needsGameInput(view.state))
    {
        const auto pending = owner.pendingDecision();
        if (const auto* creation = std::get_if<CharacterNameDecision>(&pending))
        {
            auto titleLayer = render.layer([&]
                {
                    render.drawTextWithRectNoUpdate("請輸入主角之姓名", preferences.centerX - 83, preferences.centerY - 30, 166, render.colColor(0x21), render.colColor(0x23));
                });
            render.requestFrame();
            std::string name = creation->initial;
            bool named = co_await menus.enterString(name, preferences.centerX - 43, preferences.centerY + 10, 86, 100);
            owner.beginAction(AnswerCharacterName{creation->id, name, !named});
        }
        else if (const auto* creation = std::get_if<StartingStatsDecision>(&pending))
        {
            auto statusLayer = render.layer([&]
                {
                    menus.showStatus(0);
                });
            render.requestFrame();
            bool accept = co_await acceptStartingStats(creation->fixedStats);
            owner.beginAction(AnswerStartingStats{creation->id, accept});
        }
        else { co_await driveGuiGameStep(); continue; }
        co_await playGuiGameEvents();
    }
    co_return;
}

UiTask<bool> GuiSession::startNewGame()
{
    owner.beginAction(BeginNewGameAction{});
    co_await driveGuiGameOperation();
    co_return view.state.control.campaignStarted;
}

UiTask<int> GuiSession::menu(std::vector<std::string> options, int selected)
{
    co_return co_await menus.menu(preferences.centerX - 120, preferences.centerY - 50,
        240, std::move(options), selected);
}

UiTask<void> GuiSession::animate(SceneAnimationEvent animation)
{
    co_await playSceneAnimation(animation);
}

UiTask<void> GuiSession::playScreenFade(bool out)
{
    co_await fade(out);
    co_return;
}

UiTask<void> GuiSession::fade(bool out)
{
    if (!out) render.initialScene(0);
    int opacity = out ? 0 : 100;
    auto fadeLayer = render.layer([&]
        {
            render.drawRectangleWithoutFrame(render.surfaces().screen, 0, 0, render.screenWidth(), render.screenHeight(), 0, opacity);
        });
    for (int step = 0; step <= 5; ++step)
    {
        opacity = out ? step * 20 : 100 - step * 20;
        render.requestFrame();
        co_await delay(std::chrono::milliseconds(16));
    }
}

void GuiSession::selectModeColor(int mode, uint32_t& color1, uint32_t& color2, std::string& str)
{
    switch (mode)
    {
    case 0:
        color1 = render.colColor(0x10);
        color2 = render.colColor(0x14);
        str = "-%d";
        break;
    case 1:
        color1 = render.colColor(0x50);
        color2 = render.colColor(0x53);
        str = "-%d";
        break;
    case 2:
        color1 = render.colColor(0x30);
        color2 = render.colColor(0x32);
        str = "+%d";
        break;
    case 3:
        color1 = render.colColor(0x07);
        color2 = render.colColor(0x05);
        str = "+%d";
        break;
    case 4:
        color1 = render.colColor(0x91);
        color2 = render.colColor(0x93);
        str = "-%d";
        break;
    default:
        color1 = render.colColor(0x10);
        color2 = render.colColor(0x14);
        str = "-%d";
        break;
    }
}

UiTask<void> GuiSession::playItemChange(const ItemChangeEvent& change)
{

    const int x = change.inBattle ? 190 : preferences.centerX;
    auto itemChangePaint = [&]
    {
        render.drawRectangle(render.surfaces().screen, x - 85, 98, 170, 76, 0, render.colColor(255), 50);
        render.drawShadowText(change.amount >= 0 ? "得到物品" : "失去物品", x - 80, 100, render.colColor(0x21), render.colColor(0x23));
        render.drawShadowText(change.name, x - 80, 125, render.colColor(0x05), render.colColor(0x07));
        render.drawShadowText("數量", x - 80, 150, render.colColor(0x64), render.colColor(0x66));
        render.drawEngShadowText(std::format(" {:5d}", change.amount), x, 150, render.colColor(0x64), render.colColor(0x66));
    };
    auto itemChangeLayer = render.layer(itemChangePaint);
    render.requestFrame();
    co_await menus.key();
    itemChangeLayer.hide();
    render.requestFrame();
}
UiTask<void> GuiSession::playBattleStarted(const BattleStartedEvent& started)
{
    co_await fade(true);
    render.prepareBattleMap(started.scene);
    previousBattleMusic = audio.currentMusic();
    audio.stopMusic();
    audio.playMusic(started.music, -1);
    render.prepareBattleAssets(started);
}
UiTask<void> GuiSession::playRoleProgress(const RoleProgressEvent& progress)
{
    auto progressPaint = [&]
    {
        if (progress.kind == RoleProgressKind::Level)
        {
            menus.showStatus(progress.roleId, progress.role, 97, 65);
            render.drawTextWithRectNoUpdate("昇級", 58, preferences.centerY - 150, 46, render.colColor(0x23), render.colColor(0x21));
        }
        else if (progress.kind == RoleProgressKind::Experience)
        {
            menus.showSimpleStatus(progress.role, 100, 50);
            render.drawRectangle(render.surfaces().screen, 100, 235, 145, 25, 0, render.colColor(255), 50);
            render.drawShadowText("得經驗", 103, 237, render.colColor(0x23), render.colColor(0x21));
            render.drawEngShadowText(std::format("{:5d}", progress.amount), 188, 237, render.colColor(0x66), render.colColor(0x64));
        }
        else
        {
            menus.showSimpleStatus(progress.role, 440, 50);
            const auto title = progress.kind == RoleProgressKind::Practice ? std::format("{} 練成{}次", progress.item, progress.amount) : progress.kind == RoleProgressKind::Consumed ? std::format("服用 {}", progress.item) :
                                                                                                                                                                                        std::format("製藥成功 {} 數量{}", progress.item, progress.amount);
            render.drawTextWithRectNoUpdate(title, 40, 70, std::max(320, drawLength(title) * 10 + 6), render.colColor(0x21), render.colColor(0x23));
            if (progress.before)
            {
                int row = 0;
                for (size_t field = 0; field < std::size(ItemEffects); ++field)
                {
                    const int delta = progress.role.*ItemEffects[field].role - progress.before.value().*ItemEffects[field].role;
                    if (!delta)
                    {
                        continue;
                    }
                    const auto line = std::format("{} {:+d}", ItemEffects[field].label, delta);
                    render.drawShadowText(line, 43 + (row / 12) * 195, 110 + (row % 12) * 22, render.colColor(0x64), render.colColor(0x66));
                    ++row;
                }
                if (!row)
                {
                    render.drawShadowText("未增加屬性", 43, 110, render.colColor(5), render.colColor(7));
                }
            }
        }
    };
    auto progressLayer = render.layer(progressPaint);
    render.requestFrame();
    if (progress.acknowledge) co_await menus.key();
    else co_await delay(std::chrono::milliseconds(500));
}
void GuiSession::drawBattleSnapshot(const BattleSceneImage& scene, int actionActor, int actionFrame,
    const BattleEffectEvent* effect, int effectFrame, int minimumDelay)
{
    render.prepareBattleMap(scene);
    render.loadBfieldPart(scene.cameraX, scene.cameraY);
    int actors[64][64], delays[64][64]{};
    std::fill(&actors[0][0], &actors[0][0] + 4096, -1);
    for (int actor = 0; actor < static_cast<int>(scene.actors.size()); ++actor)
    {
        const auto& image = scene.actors[actor];
        if (!image.actor.Dead) actors[image.actor.X][image.actor.Y] = actor;
    }
    if (effect) for (const auto& cell : effect->cells) delays[cell.x][cell.y] = cell.delay;
    for (int x = 0; x < 64; ++x) for (int y = 0; y < 64; ++y)
    {
        const int actor = actors[x][y];
        const auto pos = render.getPositionOnScreen(x, y, scene.cameraX, scene.cameraY);
        if (actor >= 0)
        {
            const auto& image = scene.actors[actor];
            bool flash = false;
            if (effect && delays[x][y] > 0)
                flash = effect->forTeam ? image.actor.Team == scene.actors[effect->actor].actor.Team
                    : image.actor.Team != scene.actors[effect->actor].actor.Team;
            const int mix = flash ? 10 + visualRandom() % 40 : 0;
            if (actor == actionActor && actionFrame >= 0)
                render.drawFPic(image.role.HeadNum, actionFrame, pos.x, pos.y, 0, 75, calBlock(x, y), 0, 0);
            else if (effect && actor == effect->actor && image.actor.Pic > 0)
                render.drawFPic(image.role.HeadNum, image.actor.Pic, pos.x, pos.y, 0, 75, calBlock(x, y), 0xFFFFFFFF, mix);
            else render.drawBattleActorImage(image, x, y, scene.cameraX, scene.cameraY, image.actor.Face, 0xFFFFFFFF, mix, 75);
        }
        if (effect && delays[x][y] > 0)
        {
            const int frame = effectFrame + minimumDelay - delays[x][y];
            int begin = 0;
            for (int index = 0; index < effect->effect; ++index) begin += view.content.effectList[index];
            if (frame >= begin && frame < begin + view.content.effectList[effect->effect])
                render.drawEPic(frame, pos.x, pos.y, 0, 25, calBlock(x, y), 0, 0);
        }
    }
    std::vector<TBattleRole> progress;
    for (const auto& image : scene.actors) progress.push_back(image.actor);
    render.drawProgress(progress, scene.progress);
}
UiTask<void> GuiSession::playBattleAction(const BattleActionAnimationEvent& action)
{
    int frame = action.begin;
    auto frameBackground = render.background([&]
        {
            drawBattleSnapshot(action.scene, action.actor, frame);
        });
    for (; frame <= action.end; ++frame)
    {
        if (frame == action.soundAt && action.sound >= 0) audio.playAttackSound(action.sound, 0);
        render.requestFrame();
        co_await delay(std::chrono::milliseconds(preferences.battleSpeed));
    }
}
UiTask<void> GuiSession::playBattleEffect(const BattleEffectEvent& effect)
{
    int minimum = 1000, maximum = 0, begin = 0;
    for (const auto& cell : effect.cells) { minimum = std::min(minimum, cell.delay); maximum = std::max(maximum, cell.delay); }
    for (int index = 0; index < effect.effect; ++index) begin += view.content.effectList[index];
    const auto aim = render.getPositionOnScreen(effect.scene.aimX, effect.scene.aimY, preferences.centerX, preferences.centerY);
    const auto camera = render.getPositionOnScreen(effect.scene.cameraX, effect.scene.cameraY, preferences.centerX, preferences.centerY);
    audio.playSound(effect.effect, 0, aim.x - camera.x, camera.y - aim.y,
        -((effect.scene.aimX + effect.scene.aimY) - (effect.scene.cameraX + effect.scene.cameraY)) * 9);
    const int end = begin + view.content.effectList[effect.effect] - 1;
    // The original loop draws once even when no effect cell is selected.
    int frame = begin;
    auto frameBackground = render.background([&]
        {
            drawBattleSnapshot(effect.scene, -1, -1, &effect, frame, minimum);
        });
    for (; frame <= std::max(begin, end + maximum - minimum); ++frame)
    {
        render.requestFrame();
        co_await delay(std::chrono::milliseconds(preferences.battleSpeed));
    }
}
UiTask<void> GuiSession::playBattleNumbers(const BattleNumbersEvent& numbers)
{
    uint32_t color1, color2;
    std::string format;
    selectModeColor(numbers.mode, color1, color2, format);
    int frame = 0;
    auto frameBackground = render.background([&]
        {
            drawBattleSnapshot(numbers.scene);
            for (const auto& image : numbers.scene.actors)
                if (image.actor.ShowNumber > 0)
                {
                    char text[32];
                    std::snprintf(text, sizeof(text), format.c_str(), image.actor.ShowNumber);
                    const auto pos = render.getPositionOnScreen(image.actor.X, image.actor.Y, numbers.scene.cameraX, numbers.scene.cameraY);
                    render.drawEngShadowText(text, pos.x - 10, pos.y - 40 - frame * 2, color1, color2);
                }
        });
    for (; frame <= 10; ++frame)
    {
        render.requestFrame();
        co_await delay(std::chrono::milliseconds(preferences.battleSpeed));
    }
}
void GuiSession::drawBattleImages(const BattleSceneImage& scene, int cameraX, int cameraY,
    int movingActor, int movingFace, int fade)
{
    const auto& images = scene.actors;
    render.prepareBattleMap(scene);
    render.loadBfieldPart(cameraX, cameraY);
    std::vector<int> order;
    for (int actor = 0; actor < static_cast<int>(images.size()); ++actor)
        if (!images[actor].actor.Dead) order.push_back(actor);
    auto position = [&](int actor) {
        return actor == movingActor ? TPosition{cameraX, cameraY} : TPosition{images[actor].actor.X, images[actor].actor.Y};
    };
    std::sort(order.begin(), order.end(), [&](int a, int b) {
        const auto left = position(a), right = position(b);
        return left.x < right.x || (left.x == right.x && left.y < right.y);
    });
    for (int actor : order)
    {
        const auto p = position(actor);
        const int alpha = images[actor].role.CurrentHP <= 0 ? fade : 0;
        render.drawBattleActorImage(images[actor], p.x, p.y, cameraX, cameraY,
            actor == movingActor ? movingFace : images[actor].actor.Face, 0, alpha, alpha * 256 + 75);
    }
    std::vector<TBattleRole> progress;
    for (const auto& image : images) progress.push_back(image.actor);
    render.drawProgress(progress, scene.progress);
}
UiTask<void> GuiSession::playBattleMovement(const BattleMovementEvent& movement)
{
    if (movement.path.empty()) co_return;
    TPosition previous = movement.path.front();
    for (size_t step = 1; step < movement.path.size(); ++step)
    {
        const auto p = movement.path[step];
        const int face = p.x > previous.x ? 3 : p.x < previous.x ? 0 : p.y < previous.y ? 2 : 1;
        auto frameBackground = render.background([&]
            {
                drawBattleImages(movement.scene, p.x, p.y, movement.actor, face);
            });
        render.requestFrame();
        co_await delay(std::chrono::milliseconds(preferences.battleSpeed));
        previous = p;
    }
}

UiTask<void> GuiSession::driveGuiGameStep()
{
    if (view.state.battle.battleControl.has_value())
    {
        const auto action = co_await input.nextAction({}, std::chrono::milliseconds(0));

        if (input.autoEscape() || (action && action->kind == UiActionKind::Cancel))
        {
            owner.beginAction(InterruptBattleAutoAction{});
            input.clearAutoEscape();
            input.setKey(0);
            input.setButton(0);
        }
    }
    const auto pending = owner.pendingDecision();
    if (co_await answerGuiScriptInput()) {}
    else if (const auto* roster = std::get_if<BattleRosterDecision>(&pending))
    {
        const auto result = owner.beginAction(AnswerBattleRoster{roster->id, co_await menus.selectTeamMembers()});
    }
    else if (const auto* turn = std::get_if<BattleCommandDecision>(&pending))
    {
        render.requestFrame();
        const auto command = co_await menus.selectGuiBattleCommand(turn->actor);
        const auto result = owner.beginAction(SubmitBattleAction{turn->id, command});
    }
    else
    {
        auto advanced = owner.advanceAutomatic({1});
        co_await playGuiGameEvents(std::move(advanced.events));
    }
    co_await playGuiGameEvents();
    co_return;
}

UiTask<bool> GuiSession::answerGuiScriptInput()
{
    const auto pending = owner.pendingDecision();
    if (const auto* decision = std::get_if<ScriptChoiceDecision>(&pending))
    {
        co_await answerScriptChoice(*decision);
    }
    else if (const auto* decision = std::get_if<ScriptNumberDecision>(&pending))
    {
        int number = co_await enterNumber(decision->minimum, decision->maximum, preferences.centerX, preferences.centerY - 100, decision->initial);
        owner.beginAction(AnswerScriptNumber{decision->id, number});
    }
    else if (const auto* decision = std::get_if<ScriptTextDecision>(&pending))
    {
        auto titleLayer = render.layer([&]
            {
                render.drawTextWithRectNoUpdate(decision->title, preferences.centerX - 133, preferences.centerY - 30, 266, render.colColor(0x21), render.colColor(0x23));
            });
        std::string text = decision->initial;
        bool accepted = co_await menus.enterString(text, preferences.centerX - 43, preferences.centerY + 10, 86, 20);
        owner.beginAction(AnswerScriptText{decision->id, text, !accepted});
    }
    else if (const auto* decision = std::get_if<ScriptAimDecision>(&pending))
    {
        const auto request = *decision;
        GuiBattleAimResult result{false, request.originX, request.originY};
        {
            GuiBattleAim aim{request.actor, request.originX, request.originY, request.range};
            std::memcpy(aim.selection.distance, view.state.battle.battleField[3], sizeof(aim.selection.distance));
            result = co_await menus.selectGuiBattleAim(aim);
        }
        owner.beginAction(AnswerScriptAim{request.id, result.x, result.y, !result.accepted});
    }
    else co_return false;
    co_return true;
}

UiTask<void> GuiSession::answerScriptChoice(ScriptChoiceDecision decision)
{
    if (decision.effect == ScriptChoiceEffect::StoreKey)
    {
        int key = co_await menus.key();
        switch (key)
        {
        case SDLK_LEFT: key = 154; break;
        case SDLK_RIGHT: key = 156; break;
        case SDLK_UP: key = 158; break;
        case SDLK_DOWN: key = 152; break;
        default: key = static_cast<int16_t>(key); break;
        }
        owner.beginAction(AnswerScriptKey{decision.id, key});
    }
    else
    {
        const int selected = co_await menu(std::move(decision.options));
        owner.beginAction(AnswerScriptChoice{decision.id, selected});
    }
}

UiTask<void> GuiSession::playGuiGameEvents()
{
    auto events = owner.advanceAutomatic({0}).events;
    co_await playGuiGameEvents(std::move(events));
    co_return;
}

UiTask<void> GuiSession::playGuiGameEvents(std::vector<PresentationEvent> events)
{
    co_await present(std::move(events));
    co_return;
}

UiTask<void> GuiSession::present(std::vector<PresentationEvent> events)
{
    auto show = [this](const auto& cue) -> UiTask<void> {
            struct PresentationScope
            {
                GuiRenderer& render;
                explicit PresentationScope(GuiRenderer& render) : render(render) { render.beginBattlePresentation(); }
                ~PresentationScope() { render.endBattlePresentation(); }
            } presentation(render);
            using T = std::decay_t<decltype(cue)>;
            if constexpr (std::is_same_v<T, DialogueEvent>) co_await dialogue(cue.text, cue.head, cue.mode);
            else if constexpr (std::is_same_v<T, PartySkillEffectEvent>)
            {
                {
                    render.requestFrame();
                    auto skillPaint = [&]
                    {
                        render.drawRectangle(render.surfaces().screen, 115, 98, 155, cue.skill == PartySkill::Medicine ? 76 : 51, 0, render.colColor(255), 30);
                        render.drawBig5ShadowText(cue.role.Name, 120, 100, render.colColor(0x21), render.colColor(0x23));
                        render.drawShadowText(cue.skill == PartySkill::Medicine ? "增加生命" : "減少中毒", 120, 125, render.colColor(5), render.colColor(7));
                        render.drawEngShadowText(std::format("{:4d}", cue.amount), 220, 125, render.colColor(0x64), render.colColor(0x66));
                        if (cue.skill == PartySkill::Medicine)
                        {
                            render.drawShadowText("減少受傷", 120, 150, render.colColor(5), render.colColor(7));
                            render.drawEngShadowText(std::format("{:4d}", cue.injury), 220, 150, render.colColor(0x64), render.colColor(0x66));
                        }
                        menus.showSimpleStatus(cue.role, 350, 50);
                    };
                    auto skillLayer = render.layer(skillPaint);
                    render.requestFrame();
                    co_await menus.key();
                    render.requestFrame();
                }
            }
            else if constexpr (std::is_same_v<T, ItemChangeEvent>) co_await playItemChange(cue);
            else if constexpr (std::is_same_v<T, ScreenFadeEvent>) co_await fade(cue.out);
            else if constexpr (std::is_same_v<T, MusicEvent>) audio.playMusic(cue.track, -1);
            else if constexpr (std::is_same_v<T, SoundEvent>) audio.playAttackSound(cue.sound, 0);
            else if constexpr (std::is_same_v<T, DelayEvent>) co_await delay(std::chrono::milliseconds(std::max(0, cue.milliseconds)));
            else if constexpr (std::is_same_v<T, PaletteWriteEvent>)
            {
                render.writePalette(cue);
            }
            else if constexpr (std::is_same_v<T, ScriptTextEvent>)
            {
                display.script.emplace_back(cue);
                if (cue.update) render.requestFrame();
            }
            else if constexpr (std::is_same_v<T, ScriptRectangleEvent>)
            {
                display.script.emplace_back(cue);
            }
            else if constexpr (std::is_same_v<T, ScriptPictureEvent>)
            {
                display.script.emplace_back(cue);
                render.requestFrame();
            }
            else if constexpr (std::is_same_v<T, ScriptNoticeEvent>) co_await playScriptNotice(cue);
            else if constexpr (std::is_same_v<T, ExtendedDialogueEvent>) co_await playExtendedDialogue(cue);
            else if constexpr (std::is_same_v<T, EndingEvent>) co_await playEnding(cue);
            else if constexpr (std::is_same_v<T, SceneAnimationEvent>) co_await playSceneAnimation(cue);
            else if constexpr (std::is_same_v<T, GameOverEvent>)
            {
                {
                    auto messageLayer = render.layer([&]
                        {
                            render.drawShadowText(" 勝敗乃兵家常事，但是……", preferences.centerX - 120, 340, render.colColor(255), render.colColor(255));
                            render.drawShadowText(" 地球上又多了一失蹤人口", preferences.centerX - 110, 370, render.colColor(255), render.colColor(255));
                        });
                    render.requestFrame();
                    co_await menus.key();
                }
            }
            else if constexpr (std::is_same_v<T, ScriptInstructionEvent>)
            {
            }
            else if constexpr (std::is_same_v<T, SceneEnteredEvent>)
            {
                render.initialScene(); render.requestFrame(); co_await exploration.sceneName(cue.scene);
            }
            else if constexpr (std::is_same_v<T, IntroductionEvent>) co_await playIntroduction(cue.text);
            else if constexpr (std::is_same_v<T, BattleMovementEvent>) co_await playBattleMovement(cue);
            else if constexpr (std::is_same_v<T, BattleActionAnimationEvent>) co_await playBattleAction(cue);
            else if constexpr (std::is_same_v<T, BattleEffectEvent>) co_await playBattleEffect(cue);
            else if constexpr (std::is_same_v<T, BattleNumbersEvent>) co_await playBattleNumbers(cue);
            else if constexpr (std::is_same_v<T, BattleCommandResolvedEvent>)
            {
            }
            else if constexpr (std::is_same_v<T, BattleCaptionEvent>)
            {
                {
                    auto frameBackground = render.background([&]
                        {
                            drawBattleSnapshot(cue.scene);
                        });
                    auto captionLayer = render.layer([&]
                        {
                            const int length = drawLength(cue.text);
                            render.drawTextWithRectNoUpdate(cue.text, preferences.centerX - length * 5, preferences.centerY - 150, length * 10 + 7,
                                render.colColor(0x14), render.colColor(0x16));
                        });
                    render.requestFrame();
                    co_await delay(std::chrono::milliseconds(500));
                }
            }
            else if constexpr (std::is_same_v<T, BattleActorReadyEvent>)
            {
                {
                    auto frameBackground = render.background([&]
                        {
                            drawBattleSnapshot(cue.scene);
                        });
                    auto captionLayer = render.layer([&]
                        {
                            menus.showSimpleStatus(cue.scene.actors[cue.actor].role, preferences.centerX + 100, 50);
                        });
                    render.requestFrame();
                    co_await delay(std::chrono::milliseconds(450));
                }
            }
            else if constexpr (std::is_same_v<T, BattleStartedEvent>) co_await playBattleStarted(cue);
            else if constexpr (std::is_same_v<T, RoleProgressEvent>) co_await playRoleProgress(cue);
            else if constexpr (std::is_same_v<T, BattleFinishedEvent>)
            {
                {
                    render.clearBattlePortraits();
                    input.setKey(0);
                    input.setButton(0);
                    audio.stopMusic();
                    audio.playMusic(cue.music >= 0 ? cue.music : previousBattleMusic, -1);
                }
            }
            else if constexpr (std::is_same_v<T, BattleProgressEvent>)
            {
                {
                    auto frameBackground = render.background([&]
                        {
                            drawBattleSnapshot(cue.scene);
                        });
                    render.requestFrame();
                    co_await delay(std::chrono::milliseconds(5));
                }
            }
            else if constexpr (std::is_same_v<T, BattleDeathsEvent>)
            {
                    for (int fade = 0; fade <= 100; fade += 5)
                    {
                        auto frameBackground = render.background([&]
                            {
                                drawBattleImages(cue.scene, cue.scene.cameraX, cue.scene.cameraY, -1, 0, fade);
                            });
                            render.requestFrame();
                        co_await delay(std::chrono::milliseconds(preferences.battleSpeed / 2));
                    }
            }
            else if constexpr (std::is_same_v<T, SceneRefreshEvent>)
            {
                display.script.clear();
                render.initialScene(0);
                if (preferences.worldAnimationEnabled * preferences.sceneAnimationMode == 0)
                {
                    render.requestFrame();
                }
            }
        co_return;
    };
    for (const auto& value : events) co_await std::visit(show, value);
}

UiTask<void> GuiSession::showGuiCommandRejection(const ActionResult& outcome)
{
    if (outcome.accepted) co_return;
    auto promptLayer = render.layer([&]
        {
            render.drawTextWithRectNoUpdate(outcome.reason, 80, 230, 560, render.colColor(0x64), render.colColor(0x66));
        });
    render.requestFrame();
    co_await menus.waitAnyKey();
    co_return;
}
UiTask<int> GuiSession::chooseGuiPartyMember(const std::vector<PartyMemberChoice>& members, const std::string& title,
    int16_t TRole::*primary, int16_t TRole::*secondary, int16_t TRole::*tertiary)
{
    if (members.empty()) co_return -1;
    render.requestFrame();
    auto promptLayer = render.layer([&]
        {
            render.drawTextWithRectNoUpdate(title, 80, 30, std::max(132, drawLength(title) * 10 + 6), render.colColor(0x21), render.colColor(0x23));
        });
    render.requestFrame();
    std::vector<std::string> options;
    for (const auto& member : members)
    {
        auto line = member.name;
        for (auto field : {primary, secondary, tertiary})
            if (field) line += std::format(" {:4d}", view.state.campaign.roles[member.role].*field);
        options.push_back(std::move(line));
    }
    const int index = co_await menus.commonMenu(80, 65, 280, options);
    co_return index >= 0 && index < static_cast<int>(members.size()) ? members[index].role : -1;
}
UiTask<bool> GuiSession::confirmGuiItem(const std::string& title)
{
    render.requestFrame();
    auto promptLayer = render.layer([&]
        {
            render.drawTextWithRectNoUpdate(title, 80, 30, 400, render.colColor(5), render.colColor(7));
        });
    render.requestFrame();
    const std::string options[]{"取消", "繼續"};
    co_return co_await menus.commonMenu(80, 65, 45, options) == 1;
}
UiTask<ActionResult> GuiSession::useGuiItem(int item)
{
    const auto choices = queryItemUse(view, item);
    if (!choices.availability.accepted) { co_await showGuiCommandRejection(choices.availability); co_return choices.availability; }
    UseItemAction action{item};
    if (choices.requiresReplacement)
    {
        if (!co_await confirmGuiItem(choices.type == 1 ? "此物品正有人裝備，是否繼續？" : "此秘笈正有人修煉，是否繼續？"))
            co_return ActionResult{true, ActionStatus::Canceled, {}};
        action.replaceExisting = true;
    }
    if (choices.needsRecipient)
    {
        std::vector<PartyMemberChoice> members;
        for (const auto& recipient : choices.recipients) if (recipient.eligibility.accepted) members.push_back(recipient.member);
        const auto name = cp950toutf8(view.state.campaign.items[item].Name, sizeof(view.state.campaign.items[item].Name));
        const auto prompt = choices.type == 1 ? "誰要裝備 " : choices.type == 2 ? "誰要修煉 " : "誰要服用 ";
        action.recipient = co_await chooseGuiPartyMember(members, prompt + name);
        if (action.recipient < 0) co_return ActionResult{true, ActionStatus::Canceled, {}};
        const auto recipient = std::find_if(choices.recipients.begin(), choices.recipients.end(),
            [&](const auto& entry) { return entry.member.role == action.recipient; });
        if (recipient->requiresTransformation)
        {
            if (!co_await confirmGuiItem("是否自宮？")) co_return ActionResult{true, ActionStatus::Canceled, {}};
            action.acceptTransformation = true;
        }
    }
    const auto result = owner.beginAction(action);
    co_await showGuiCommandRejection(result);
    while (hasAutomaticWork(view.state) || needsGameInput(view.state)) co_await driveGuiGameStep();
    co_await playGuiGameEvents();
    co_return result;
}
UiTask<ActionResult> GuiSession::useGuiPartySkill(PartySkill skill)
{
    const auto choices = queryPartySkill(view, skill);
    if (!choices.availability.accepted) { co_await showGuiCommandRejection(choices.availability); co_return choices.availability; }
    const int actor = co_await chooseGuiPartyMember(choices.members, skill == PartySkill::Medicine ? "隊員醫療能力" : "隊員解毒能力",
        skill == PartySkill::Medicine ? &TRole::Medicine : &TRole::MedPoi);
    if (actor < 0) co_return ActionResult{true, ActionStatus::Canceled, {}};
    const int recipient = co_await chooseGuiPartyMember(choices.members, skill == PartySkill::Medicine ? "生命/受傷" : "隊員中毒程度",
        skill == PartySkill::Medicine ? &TRole::CurrentHP : &TRole::Poison,
        skill == PartySkill::Medicine ? &TRole::MaxHP : nullptr, skill == PartySkill::Medicine ? &TRole::Hurt : nullptr);
    if (recipient < 0) co_return ActionResult{true, ActionStatus::Canceled, {}};
    const auto result = owner.beginAction(UsePartySkillAction{skill, actor, recipient});
    co_await showGuiCommandRejection(result);
    co_await playGuiGameEvents();
    co_return result;
}

UiTask<void> GuiSession::playSceneAnimation(const SceneAnimationEvent& animation)
{
    if (!animation.scene || !render.surfaces().screen) co_return;
    auto image = *animation.scene;
    auto sceneBackground = render.background([&]
        {
            render.drawScene(image);
        });
    render.initialScene(image, 0);
    auto draw = [&](int milliseconds) -> UiTask<void> {
        render.requestFrame();
        co_await delay(std::chrono::milliseconds(milliseconds));
    };
    if (animation.kind == SceneAnimationKind::Pictures)
    {
        if (animation.sprites.empty()) co_return;
        const auto& first = animation.sprites.front();
        const int count = std::max(0, first.end - first.begin + 1);
        for (int frame = 0; frame <= count; ++frame)
        {
            for (const auto& sprite : animation.sprites)
            {
                if (sprite.event < 0) image.picture = (sprite.begin + frame) / 2;
                else if (sprite.event < 200)
                    for (int field = 5; field <= (sprite.fullRange ? 7 : 5); ++field)
                        image.objects[sprite.event][field] = sprite.begin + frame;
            }
            render.initialScene(image, 1);
            co_await draw(20);
        }
        co_return;
    }
    int x = animation.fromX, y = animation.fromY;
    auto move = [&](int nextX, int nextY) -> UiTask<void> {
        if (animation.kind == SceneAnimationKind::Walk)
        {
            image.face = nextX != x ? (nextX > x ? 3 : 0) : (nextY > y ? 1 : 2);
            image.x = nextX; image.y = nextY;
            image.step = image.step % 6 + 1;
            image.picture = view.content.beginWalkPic + image.face * 7 + image.step;
        }
        image.cameraX = nextX; image.cameraY = nextY;
        x = nextX; y = nextY;
        co_await draw(50);
    };
    while (y != animation.toY) co_await move(x, y + (y < animation.toY ? 1 : -1));
    while (x != animation.toX) co_await move(x + (x < animation.toX ? 1 : -1), y);
    if (animation.kind == SceneAnimationKind::Walk)
    {
        image.step = 0;
        image.picture = 2501 + image.face * 7;
        co_await draw(0);
    }
}

UiTask<void> GuiSession::playScriptNotice(const ScriptNoticeEvent& notice)
{
    const bool hasName = !notice.name.empty();
    const int width = hasName ? 145 : 220;
    const int x = preferences.centerX - width / 2;
    auto noticePaint = [&]
    {
        render.drawRectangle(render.surfaces().screen, x, 98, width, notice.detail.empty() ? (hasName ? 51 : 26) : 76, 0, render.colColor(255), 50);
        if (hasName)
        {
            render.drawShadowText(notice.name, x + 5, 100, render.colColor(0x21), render.colColor(0x23));
        }
        render.drawShadowText(notice.label, x + 5, hasName ? 125 : 100, render.colColor(5), render.colColor(7));
        if (notice.amount)
        {
            render.drawEngShadowText(std::format("{:4d}", *notice.amount), x + width - 50, hasName ? 125 : 100, render.colColor(0x64), render.colColor(0x66));
        }
        if (!notice.detail.empty())
        {
            render.drawShadowText(notice.detail, x + 5, 150, render.colColor(0x64), render.colColor(0x66));
        }
    };
    auto noticeLayer = render.layer(noticePaint);
    render.requestFrame();
    co_await menus.key();
    noticeLayer.hide();
    render.requestFrame();
}

UiTask<int> GuiSession::waitDialogueAdvance()
{
    while (true)
    {
        if (co_await input.nextEvent(std::chrono::milliseconds(20)))
        {
            const auto action = input.action();
            if (action.kind == UiActionKind::FocusLost) input.resetDialogue();
            if (auto key = input.releasedKey())
            {
                if (input.dialogueRelease(action.kind == UiActionKind::Confirm)) continue;
                co_return *key;
            }
        }
        if (input.dialogueHeld(input.confirmationHeld(), SDL_GetTicks())) co_return SDLK_RETURN;
    }
}

UiTask<void> GuiSession::dialogue(std::string talkstr, int headnum, int dismode)
{
    int headx, heady, diagx, diagy;
    switch (dismode)
    {
    case 0:
        headx = 40;
        heady = 85;
        diagx = 100;
        diagy = 30;
        break;
    case 1:
        headx = 546;
        heady = preferences.centerY * 2 - 75;
        diagx = 10;
        diagy = preferences.centerY * 2 - 130;
        break;
    case 2:
        headx = -1;
        heady = -1;
        diagx = 100;
        diagy = 30;
        break;
    case 5:
        headx = 40;
        heady = preferences.centerY * 2 - 75;
        diagx = 100;
        diagy = preferences.centerY * 2 - 130;
        break;
    case 4:
        headx = 546;
        heady = 85;
        diagx = 10;
        diagy = 30;
        break;
    default:
        headx = -1;
        heady = -1;
        diagx = 100;
        diagy = preferences.centerY * 2 - 130;
        break;
    }
    // 分行
    std::vector<std::string> lines;
    std::string cur;
    int l = 0;
    for (size_t i = 0; i < talkstr.size();)
    {
        if (talkstr[i] == '*')
        {
            if (!cur.empty())
            {
                lines.push_back(cur);
            }
            cur.clear();
            l = 0;
            i++;
            continue;
        }
        int fl = utf8follow(talkstr[i]);
        if ((uint8_t)talkstr[i] >= 0xE0)
        {
            l += 2;
        }
        else
        {
            l += 1;
        }
        cur += talkstr.substr(i, fl);
        i += fl;
        if (l >= 48)
        {
            lines.push_back(cur);
            cur.clear();
            l = 0;
        }
    }
    if (!cur.empty())
    {
        lines.push_back(cur);
    }

    size_t pageStart = 0, visibleLines = 0;
    auto dialogueLayer = render.layer([&]
        {
            render.drawRectangleWithoutFrame(render.surfaces().screen, 0, diagy - 10, preferences.centerX * 2, 120, 0, 60);
            if (headx > 0)
            {
                render.drawHeadPic(headnum, headx, heady);
            }
            for (size_t row = 0; row < visibleLines; ++row)
            {
                render.drawShadowText(lines[pageStart + row], diagx + 20, diagy + int(row) * 22, render.colColor(255), render.colColor(0));
            }
        });
    int li = 0;
    for (size_t i = 0; i < lines.size(); i++)
    {
        li++;
        visibleLines = li;
        if (li >= 4 && i < lines.size() - 1)
        {
            render.requestFrame();
            int key;
            do
            {
                key = co_await waitDialogueAdvance();
            } while (key == SDLK_LEFT || key == SDLK_RIGHT || key == SDLK_UP || key == SDLK_DOWN);
            li = 0;
            pageStart = i + 1;
            visibleLines = 0;
        }
    }
    render.requestFrame();
    int key;
    do
    {
        key = co_await waitDialogueAdvance();
    } while (key == SDLK_LEFT || key == SDLK_RIGHT || key == SDLK_UP || key == SDLK_DOWN);
    render.requestFrame();
}

UiTask<int> GuiSession::enterNumber(int minValue, int maxValue, int x, int y, int initialValue)
{
    input.cleanKeyValue();
    int value = initialValue;
    if (minValue < -32768)
    {
        minValue = -32768;
    }
    if (maxValue > 32767)
    {
        maxValue = 32767;
    }

    // 13个按钮：0-9=数字, 10=±, 11=←, 12=AC, 13=OK
    std::string str[14];
    SDL_Rect buttons[14];
    for (int i = 0; i <= 9; i++)
    {
        str[i] = std::to_string(i);
        buttons[i].x = x + (i + 2) % 3 * 35 + 20;
        buttons[i].y = y + (3 - (i + 2) / 3) * 30 + 50;
        buttons[i].w = 25;
        buttons[i].h = 23;
    }
    str[10] = "  ±";
    buttons[10].x = x + 20;
    buttons[10].y = y + 140;
    buttons[10].w = 60;
    buttons[10].h = 23;
    str[11] = "←";
    buttons[11].x = x + 125;
    buttons[11].y = y + 50;
    buttons[11].w = 35;
    buttons[11].h = 23;
    str[12] = "AC";
    buttons[12].x = x + 125;
    buttons[12].y = y + 80;
    buttons[12].w = 35;
    buttons[12].h = 23;
    str[13] = "OK";
    buttons[13].x = x + 125;
    buttons[13].y = y + 110;
    buttons[13].w = 35;
    buttons[13].h = 53;
    int lastButton = 13;

    auto strv = std::format("{}~{}", minValue, maxValue);

    int menu = -1;
    int sure = 0;    // 1=键盘, 2=鼠标
    auto numberLayer = render.layer([&]
        {
            render.drawRectangle(render.surfaces().screen, x, y, 180, 180, 0, render.colColor(255), 50);
            render.drawRectangle(render.surfaces().screen, x + 20, y + 10, 140, 23, 0, render.colColor(255), 75);
            render.drawTextWithRectNoUpdate(strv, x, y - 35, drawLength(strv) * 10 + 7, render.colColor(0x21), render.colColor(0x27));
            render.drawShadowText(std::format("{:6d}", value), x + 80, y + 10, render.colColor(0x64), render.colColor(0x66));
            for (int i = 0; i <= lastButton; ++i)
            {
                render.drawRectangle(render.surfaces().screen, buttons[i].x, buttons[i].y, buttons[i].w, buttons[i].h, 0, render.colColor(i == menu ? 0x64 : 255), 50);
                render.drawShadowText(str[i], buttons[i].x + 8, buttons[i].y + buttons[i].h / 2 - 11, render.colColor(5), render.colColor(7));
            }
        });
    render.requestFrame();

    auto buttonAt = [&](const UiAction& action)
    {
        for (int i = 0; i <= lastButton; ++i)
        {
            const auto& rect = buttons[i];
            if (action.x >= rect.x && action.x < rect.x + rect.w && action.y >= rect.y && action.y < rect.y + rect.h) return i;
        }
        return -1;
    };
    while (auto action = co_await input.nextAction())
    {
        switch (action->kind)
        {
        case UiActionKind::Key:
        case UiActionKind::Backspace:
        {
            const auto key = action->key;
            if (key >= SDLK_0 && key <= SDLK_9) menu = key - SDLK_0;
            else if (key >= SDLK_KP_1 && key <= SDLK_KP_9) menu = key - SDLK_KP_1 + 1;
            else if (key == SDLK_KP_0) menu = 0;
            else if (key == SDLK_MINUS || key == SDLK_KP_MINUS) menu = 10;
            else if (key == SDLK_DELETE || key == SDLK_BACKSPACE) menu = 11;
            else continue;
            sure = 1;
            break;
        }
        case UiActionKind::PointerMove:
            menu = buttonAt(*action);
            break;
        case UiActionKind::Confirm:
            if (action->fromPointer())
            {
                menu = buttonAt(*action);
                sure = menu >= 0 ? 2 : 0;
            }
            else { menu = lastButton; sure = 1; }
            break;
        default: continue;
        }
        // 刷新界面
        render.requestFrame();
        input.cleanKeyValue();
        // 计算数值变化
        if (sure > 0)
        {
            if (menu >= 0 && menu <= 9)
            {
                if ((double)value * 10 < 1E5)
                {
                    value = 10 * value + menu;
                }
            }
            else if (menu == 10)
            {
                value = -value;
            }
            else if (menu == 11)
            {
                value = value / 10;
            }
            else if (menu == 12)
            {
                value = 0;
            }
            else if (menu == lastButton)
            {
                break;
            }
            if (sure == 1)
            {
                menu = -1;
            }
        }
        sure = 0;
    }
    numberLayer.hide();
    int result = regionParameter(value, minValue, maxValue);
    if (result != value)
    {
        render.requestFrame();
        auto msg = std::format("依據範圍自動調整為{}！", result);
        auto noticeLayer = render.layer([&]
            {
                render.drawTextWithRectNoUpdate(msg, x, y, drawLength(msg) * 10 + 7, render.colColor(0x64), render.colColor(0x66));
            });
        render.requestFrame();
        co_await menus.waitAnyKey();
    }
    input.cleanKeyValue();
    co_return result;
}

UiTask<void> GuiSession::playEnding(const EndingEvent& ending)
{
    render.requestFrame();
    std::string str = ending.text;
    if (str.empty())
    {
        co_return;
    }
    int len = (int)str.size();
    int x = 30, y = 80;
    std::vector<std::string> visible;
    auto endingLayer = render.layer([&]
        {
            render.drawRectangleWithoutFrame(render.surfaces().screen, 0, 0, render.screenWidth(), render.screenHeight(), 0, 60);
            for (size_t row = 0; row < visible.size(); ++row)
            {
                render.drawShadowText(visible[row], x, 80 + int(row) * 25, render.colColor(255), render.colColor(255));
            }
        });
    std::string line;
    for (int i = 0; i <= len; i++)
    {
        if (i == len || str[i] == '\r')
        {
            if (!line.empty())
            {
                visible.push_back(line);
                render.requestFrame();
                y += 25;
            }
            line.clear();
            if (i < len && str[i] == '\r' && i + 1 < len && str[i + 1] == '\n')
            {
                i++;
            }
        }
        else if (str[i] == '*')
        {
            co_await menus.key();
            visible.clear();
            y = 80;
        }
        else if (str[i] != '\n')
        {
            line += str[i];
        }
    }
    co_await menus.key();
}

UiTask<void> GuiSession::playExtendedDialogue(const ExtendedDialogueEvent& dialogue)
{
    const int headnum = dialogue.head, showhead = dialogue.showHead;
    int place = dialogue.place, color = dialogue.color;
    const int rowSpacing = 25;
    const int colSpacing = 20;
    const int maxRow = 5;
    const int expressionMin = 412;
    const int expressionMax = 429;
    const std::string fullNameCode = "&&";
    const std::string surNameCode = "$$";
    const std::string givenNameCode = "%%";
    const std::string waitAnyKeyCode = "@@";
    const std::string delayCode = "##";
    const std::string nextLineCode = "**";
    const std::string changeColorCode = "^";

    int maxCol = 25;
    maxCol = (int)((preferences.centerX * 2 - (768 - maxCol * colSpacing)) / colSpacing);

    int frameX = 50;
    int frameY = preferences.centerY * 2 - 180;
    int talkX = frameX + 50;
    int talkY = frameY + 35;
    int talkW = maxCol;
    int talkH = maxRow;
    int nameX = talkX;
    int nameY = frameY + 7;
    int headX = 30, Head_Y = preferences.centerY * 2 - 120;

    if (place > 2)
    {
        place = 5 - place;
    }
    if (place == 0)
    {
        headX = 30;
        Head_Y = preferences.centerY * 2 - 120;
    }
    else if (place == 1)
    {
        headX = preferences.centerX * 2 - 200;
        Head_Y = preferences.centerY * 2 - 120;
        talkX = 30;
        nameX = talkX;
        nameY = frameY + 7;
    }
    else if (place == 2)
    {
        talkX = frameX + 70;
    }

    // 特殊颜色值
    switch (color)
    {
    case 0: color = 28515; break;
    case 1: color = 28421; break;
    case 2: color = 28435; break;
    case 3: color = 28563; break;
    case 4: color = 28466; break;
    case 5: color = 28450; break;
    }
    uint8_t foreGroundCol = color & 0xFF;
    uint8_t backGroundCol = (color & 0xFF00) >> 8;

    std::string talkStr = " " + dialogue.text;
    const auto& nameStr = dialogue.name;

    struct TextRun
    {
        std::string text;
        int x, y;
        uint32_t foreground, background;
    };
    std::vector<TextRun> visibleText;
    auto dialogueLayer = render.layer([&]
        {
            render.drawRectangleWithoutFrame(render.surfaces().screen, 0, frameY, preferences.centerX * 2, 170, 0, 40);
            if (showhead == 0 && headnum >= 0)
            {
                render.drawHeadPic(headnum, headX, Head_Y);
            }
            if (!nameStr.empty() || showhead != 0)
            {
                render.drawShadowText(nameStr, nameX, nameY, render.colColor(5), render.colColor(7));
            }
            for (const auto& run : visibleText)
            {
                render.drawShadowText(run.text, run.x, run.y, run.foreground, run.background);
            }
        });
    // 显示对话
    render.requestFrame();
    uint32_t drawForeGroundCol = render.colColor(foreGroundCol);
    uint32_t drawBackGroundCol = render.colColor(backGroundCol);
    int len = (int)talkStr.size();
    int i = 0;    // 0-based index in C++
    input.cleanKeyValue();
    while (true)
    {
        visibleText.clear();
        render.requestFrame();

        int ix = 0, iy = 0;
        bool skipSync = false;
        while (true)
        {
            const auto action = co_await input.nextAction({}, std::chrono::milliseconds(skipSync || preferences.skipTalk ? 0 : 5));
            // ESC / 右键 - 跳过
            if (action && action->kind == UiActionKind::Cancel)
            {
                skipSync = true;
                preferences.skipTalk = 1;
                break;
            }
            // Enter/Space/左键 - 加速
            if (action && action->kind == UiActionKind::Confirm)
            {
                skipSync = true;
                preferences.skipTalk = 0;
            }
            if (!(ix < talkW && iy < talkH && i < len))
            {
                break;
            }

            // 检查@@等待按键
            if (i + 1 < len && talkStr.substr(i, 2) == waitAnyKeyCode)
            {
                i += 2;
                co_await waitDialogueAdvance();
                continue;
            }
            // 检查##延时
            if (i + 1 < len && talkStr.substr(i, 2) == delayCode)
            {
                i += 2;
                co_await delay(std::chrono::milliseconds(500));
                continue;
            }
            // 检查**换行
            if (i + 1 < len && talkStr.substr(i, 2) == nextLineCode)
            {
                iy++;
                ix = 0;
                i += 2;
                if (iy >= talkH)
                {
                    if (i < len)
                    {
                        co_await waitDialogueAdvance();
                    }
                    break;
                }
                continue;
            }
            // 检查颜色更换 ^0-^5
            bool changed = false;
            for (int i2 = 0; i2 <= 5; i2++)
            {
                char code[3] = { '^', (char)('0' + i2), 0 };
                if (i + 1 < len && talkStr.substr(i, 2) == code)
                {
                    drawBackGroundCol = render.colColor(0x6F);
                    switch (i2)
                    {
                    case 0: drawForeGroundCol = render.colColor(0x63); break;
                    case 1: drawForeGroundCol = render.colColor(0x05); break;
                    case 2: drawForeGroundCol = render.colColor(0x13); break;
                    case 3: drawForeGroundCol = render.colColor(0x93); break;
                    case 4: drawForeGroundCol = render.colColor(0x32); break;
                    case 5: drawForeGroundCol = render.colColor(0x22); break;
                    }
                    i += 2;
                    changed = true;
                    break;
                }
            }
            if (changed)
            {
                continue;
            }
            // 检查^^ 恢复默认颜色
            if (i + 1 < len && talkStr.substr(i, 2) == "^^")
            {
                drawBackGroundCol = render.colColor(backGroundCol);
                drawForeGroundCol = render.colColor(foreGroundCol);
                i += 2;
                continue;
            }
            // 写字符
            if (i < len)
            {
                int len_utf8 = utf8follow(talkStr[i]);
                std::string tempstr = talkStr.substr(i, len_utf8);
                int xtemp = talkX + colSpacing * ix;
                // Pascal: uint16(tempstr[1]) < $1000 始终为真, 所有字符都 +5
                xtemp += 5;
                visibleText.push_back({ tempstr, xtemp, talkY + rowSpacing * iy, drawForeGroundCol, drawBackGroundCol });
                i += len_utf8;
            }
            if (!skipSync && preferences.skipTalk == 0)
            {
                render.requestFrame();
            }
            ix++;
            if (ix >= talkW || iy >= talkH)
            {
                ix = 0;
                iy++;
                if (iy >= talkH)
                {
                    if (i < len)
                    {
                        render.requestFrame();
                        if (preferences.skipTalk == 0)
                        {
                            co_await waitDialogueAdvance();
                            if (skipSync)
                            {
                                co_await waitDialogueAdvance();
                            }
                            skipSync = false;
                        }
                    }
                    render.requestFrame();
                    break;
                }
            }
        }
        if (i >= len)
        {
            break;
        }
    }
    render.requestFrame();
    if (preferences.skipTalk == 0)
    {
        co_await waitDialogueAdvance();
        if (false)
        {
            co_await waitDialogueAdvance();    // skipSync is local, already handled
        }
    }
}

// StartAmi: 显示开场文字(list/start.txt)
UiTask<void> GuiSession::playIntroduction(std::string str)
{
    co_await fade(true);

    if (str.empty())
    {
        co_return;
    }
    int len = (int)str.size();
    str.push_back('\r');

    int x = 30, y = 80;
    std::vector<std::string> visible;
    auto introductionLayer = render.layer([&]
        {
            render.drawRectangleWithoutFrame(render.surfaces().screen, 0, 0, render.screenWidth(), render.screenHeight(), 0, 60);
            for (size_t row = 0; row < visible.size(); ++row)
            {
                render.drawShadowText(visible[row], x, 80 + int(row) * 25, render.colColor(255), render.colColor(255));
            }
        });

    int p = 0;
    for (int i = 0; i <= len; i++)
    {
        if (str[i] == '\n')
        {
            str[i] = ' ';
        }
        if (str[i] == '\r')
        {
            std::string line = str.substr(p, i - p);
            visible.push_back(line);
            p = i + 1;
            y += 25;
            render.requestFrame();
        }
        if (str[i] == '*')
        {
            str[i] = ' ';
            y = 80;
            co_await menus.key();
            visible.clear();
        }
    }
    co_await menus.key();
    co_await fade(true);
    introductionLayer.hide();
}

} // namespace kysppc
