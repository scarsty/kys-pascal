#include "kys_battle_gui.h"
#include "kys_gui_context.h"
#include "kys_frontend.h"
#include "kys_content_io.h"
#include "kys_script_gui.h"
#include "kys_draw.h"
#include "kys_audio.h"
#include "kys_assets.h"
#include "kys_engine_draw.h"
#include "kys_engine_text.h"
#include "kys_gui_platform.h"
#include "kys_gui_utils.h"
#include "kys_gui_startup.h"
#include "kys_gui_exploration.h"
#include "kys_gui_menu.h"
#include "kys_gui_status.h"
#include "kys_save.h"
#include <algorithm>
#include <cstdlib>
#include <cstdio>
#include <format>

namespace kysppc
{

int visualRandom() { return std::rand(); }

int screenWidth(GuiResources& gui) { return gui.surfaces().screen ? gui.surfaces().screen->w : gui.centerX * 2; }

int screenHeight(GuiResources& gui) { return gui.surfaces().screen ? gui.surfaces().screen->h : gui.centerY * 2; }

void playScreenFade(GuiContext& game, bool out)
{
    if (!out) initialScene(game, 0);
    for (int step = 0; step <= 5; ++step)
    {
        if (!out) redraw(game);
        drawRectangleWithoutFrame(game, game.gui->surfaces().screen, 0, 0, screenWidth(*game.gui), screenHeight(*game.gui), 0, out ? step * 20 : 100 - step * 20);
        updateScreen(game, game.gui->surfaces().screen, 0, 0, screenWidth(*game.gui), screenHeight(*game.gui));
    }
}

namespace
{
void selectModeColor(GuiContext& game, int mode, uint32_t& color1, uint32_t& color2, std::string& str)
{
    switch (mode)
    {
    case 0:
        color1 = colColor(game, 0x10);
        color2 = colColor(game, 0x14);
        str = "-%d";
        break;
    case 1:
        color1 = colColor(game, 0x50);
        color2 = colColor(game, 0x53);
        str = "-%d";
        break;
    case 2:
        color1 = colColor(game, 0x30);
        color2 = colColor(game, 0x32);
        str = "+%d";
        break;
    case 3:
        color1 = colColor(game, 0x07);
        color2 = colColor(game, 0x05);
        str = "+%d";
        break;
    case 4:
        color1 = colColor(game, 0x91);
        color2 = colColor(game, 0x93);
        str = "-%d";
        break;
    default:
        color1 = colColor(game, 0x10);
        color2 = colColor(game, 0x14);
        str = "-%d";
        break;
    }
}

void prepareBattleMap(GuiContext& game, const BattleSceneImage& scene)
{
    if (scene.map && game.gui->displayedBattleMap != scene.map)
    {
        initialBFieldImage(game, *scene.map);
        game.gui->displayedBattleMap = scene.map;
    }
}
void playItemChange(GuiContext& game, const ItemChangeEvent& change)
{

    const int x = change.inBattle ? 190 : game.gui->centerX;
    drawRectangle(game, game.gui->surfaces().screen, x - 85, 98, 170, 76, 0, colColor(game, 255), 50);
    drawShadowText(game, change.amount >= 0 ? "得到物品" : "失去物品", x - 80, 100, colColor(game, 0x21), colColor(game, 0x23));
    drawShadowText(game, change.name, x - 80, 125, colColor(game, 0x05), colColor(game, 0x07));
    drawShadowText(game, "數量", x - 80, 150, colColor(game, 0x64), colColor(game, 0x66));
    drawEngShadowText(game, std::format(" {:5d}", change.amount), x, 150, colColor(game, 0x64), colColor(game, 0x66));
    updateScreen(game, game.gui->surfaces().screen, 0, 0, screenWidth(*game.gui), screenHeight(*game.gui));
    waitAnyKey(game);
    redraw(game);
    updateScreen(game, game.gui->surfaces().screen, 0, 0, screenWidth(*game.gui), screenHeight(*game.gui));
}
void playBattleStarted(GuiContext& game, const BattleStartedEvent& started)
{
    playScreenFade(game, true);
    prepareBattleMap(game, started.scene);
    game.gui->previousBattleMusic = game.gui->audio.currentMusic();
    game.gui->audio.stopMusic();
    game.gui->audio.playMusic(started.music, -1);
    if (started.progress) game.gui->bHead.resize(started.scene.actors.size());
    for (size_t actor = 0; actor < started.scene.actors.size(); ++actor)
    {
        const int head = started.scene.actors[actor].role.HeadNum;
        if (started.progress)
        {
            if (!game.gui->surfaces().headSurface[head]) game.gui->surfaces().headSurface[head] = loadSurfaceFromFile(std::format("{}head/{}.png", game.view.content.appPath, head));
            game.gui->bHead[actor] = game.gui->surfaces().headSurface[head];
            if (!game.gui->bHead[actor])
            {
                game.gui->surfaces().headSurface[head] = game.gui->bHead[actor] = SDL_CreateSurface(56, 71, SDL_GetPixelFormatForMasks(32, rMask, gMask, bMask, aMask));
                SDL_FillSurfaceRect(game.gui->bHead[actor], nullptr, 1);
                SDL_SetSurfaceColorKey(game.gui->bHead[actor], true, 1);
                drawHeadPic(game, head, 0, 0, game.gui->bHead[actor]);
            }
        }
        const auto path = std::format("{}fight/fight{:03d}", game.view.content.appPath, head);
        game.gui->fPicAmount = loadIdxGrp(path + ".idx", path + ".grp", game.gui->fIdx[head], game.gui->fPic[head]);
    }
}
void playRoleProgress(GuiContext& game, const RoleProgressEvent& progress)
{

    redraw(game);
    recordFreshScreen(game, 0, 0, screenWidth(*game.gui), screenHeight(*game.gui));
    if (progress.kind == RoleProgressKind::Level)
    {
        showStatus(game, progress.roleId, progress.role, 97, 65);
        drawTextWithRect(game, "昇級", 58, game.gui->centerY - 150, 46, colColor(game, 0x23), colColor(game, 0x21));
    }
    else if (progress.kind == RoleProgressKind::Experience)
    {
        showSimpleStatus(game, progress.role, 100, 50);
        drawRectangle(game, game.gui->surfaces().screen, 100, 235, 145, 25, 0, colColor(game, 255), 50);
        drawShadowText(game, "得經驗", 103, 237, colColor(game, 0x23), colColor(game, 0x21));
        drawEngShadowText(game, std::format("{:5d}", progress.amount), 188, 237, colColor(game, 0x66), colColor(game, 0x64));
    }
    else
    {
        showSimpleStatus(game, progress.role, 440, 50);
        const auto title = progress.kind == RoleProgressKind::Practice ? std::format("{} 練成{}次", progress.item, progress.amount)
            : progress.kind == RoleProgressKind::Consumed ? std::format("服用 {}", progress.item)
            : std::format("製藥成功 {} 數量{}", progress.item, progress.amount);
        drawTextWithRect(game, title, 40, 70, std::max(320, drawLength(title) * 10 + 6), colColor(game, 0x21), colColor(game, 0x23));
        if (progress.before)
        {
            int row = 0;
            for (size_t field = 0; field < std::size(ItemEffects); ++field)
            {
                const int delta = progress.role.*ItemEffects[field].role - progress.before.value().*ItemEffects[field].role;
                if (!delta) continue;
                const auto line = std::format("{} {:+d}", ItemEffects[field].label, delta);
                drawShadowText(game, line, 43 + (row / 12) * 195, 110 + (row % 12) * 22, colColor(game, 0x64), colColor(game, 0x66));
                ++row;
            }
            if (!row) drawShadowText(game, "未增加屬性", 43, 110, colColor(game, 5), colColor(game, 7));
        }
    }
    updateScreen(game, game.gui->surfaces().screen, 0, 0, screenWidth(*game.gui), screenHeight(*game.gui));
    if (progress.acknowledge) waitAnyKey(game);
    else SDL_Delay(500);
}
void drawBattleSnapshot(GuiContext& game, const BattleSceneImage& scene, int actionActor = -1, int actionFrame = -1,
    const BattleEffectEvent* effect = nullptr, int effectFrame = 0, int minimumDelay = 0)
{
    prepareBattleMap(game, scene);
    loadBfieldPart(game, scene.cameraX, scene.cameraY);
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
        const auto pos = getPositionOnScreen(*game.gui, x, y, scene.cameraX, scene.cameraY);
        if (actor >= 0)
        {
            const auto& image = scene.actors[actor];
            bool flash = false;
            if (effect && delays[x][y] > 0)
                flash = effect->forTeam ? image.actor.Team == scene.actors[effect->actor].actor.Team
                    : image.actor.Team != scene.actors[effect->actor].actor.Team;
            const int mix = flash ? 10 + visualRandom() % 40 : 0;
            if (actor == actionActor && actionFrame >= 0)
                drawFPic(game, image.role.HeadNum, actionFrame, pos.x, pos.y, 0, 75, calBlock(x, y), 0, 0);
            else if (effect && actor == effect->actor && image.actor.Pic > 0)
                drawFPic(game, image.role.HeadNum, image.actor.Pic, pos.x, pos.y, 0, 75, calBlock(x, y), 0xFFFFFFFF, mix);
            else drawBattleActorImage(game, image, x, y, scene.cameraX, scene.cameraY, image.actor.Face, 0xFFFFFFFF, mix, 75);
        }
        if (effect && delays[x][y] > 0)
        {
            const int frame = effectFrame + minimumDelay - delays[x][y];
            int begin = 0;
            for (int index = 0; index < effect->effect; ++index) begin += game.view.content.effectList[index];
            if (frame >= begin && frame < begin + game.view.content.effectList[effect->effect])
                drawEPic(game, frame, pos.x, pos.y, 0, 25, calBlock(x, y), 0, 0);
        }
    }
    std::vector<TBattleRole> progress;
    for (const auto& image : scene.actors) progress.push_back(image.actor);
    drawProgress(game, progress, scene.progress);
}
void playBattleAction(GuiContext& game, const BattleActionAnimationEvent& action)
{
    for (int frame = action.begin; frame <= action.end; ++frame)
    {
        checkBasicEvent(game);
        drawBattleSnapshot(game, action.scene, action.actor, frame);
        if (frame == action.soundAt && action.sound >= 0) game.gui->audio.playAttackSound(action.sound, 0);
        updateScreen(game, game.gui->surfaces().screen, 0, 0, screenWidth(*game.gui), screenHeight(*game.gui));
        SDL_Delay(game.gui->battleSpeed);
    }
}
void playBattleEffect(GuiContext& game, const BattleEffectEvent& effect)
{
    int minimum = 1000, maximum = 0, begin = 0;
    for (const auto& cell : effect.cells) { minimum = std::min(minimum, cell.delay); maximum = std::max(maximum, cell.delay); }
    for (int index = 0; index < effect.effect; ++index) begin += game.view.content.effectList[index];
    const auto aim = getPositionOnScreen(*game.gui, effect.scene.aimX, effect.scene.aimY, game.gui->centerX, game.gui->centerY);
    const auto camera = getPositionOnScreen(*game.gui, effect.scene.cameraX, effect.scene.cameraY, game.gui->centerX, game.gui->centerY);
    game.gui->audio.playSound(effect.effect, 0, aim.x - camera.x, camera.y - aim.y,
        -((effect.scene.aimX + effect.scene.aimY) - (effect.scene.cameraX + effect.scene.cameraY)) * 9);
    const int end = begin + game.view.content.effectList[effect.effect] - 1;
    // The original loop draws once even when no effect cell is selected.
    for (int frame = begin; frame <= std::max(begin, end + maximum - minimum); ++frame)
    {
        checkBasicEvent(game);
        drawBattleSnapshot(game, effect.scene, -1, -1, &effect, frame, minimum);
        updateScreen(game, game.gui->surfaces().screen, 0, 0, screenWidth(*game.gui), screenHeight(*game.gui));
        SDL_Delay(game.gui->battleSpeed);
    }
}
void playBattleNumbers(GuiContext& game, const BattleNumbersEvent& numbers)
{
    uint32_t color1, color2;
    std::string format;
    selectModeColor(game, numbers.mode, color1, color2, format);
    for (int frame = 0; frame <= 10; ++frame)
    {
        checkBasicEvent(game);
        drawBattleSnapshot(game, numbers.scene);
        for (const auto& image : numbers.scene.actors)
            if (image.actor.ShowNumber > 0)
            {
                char text[32];
                std::snprintf(text, sizeof(text), format.c_str(), image.actor.ShowNumber);
                const auto pos = getPositionOnScreen(*game.gui, image.actor.X, image.actor.Y, numbers.scene.cameraX, numbers.scene.cameraY);
                drawEngShadowText(game, text, pos.x - 10, pos.y - 40 - frame * 2, color1, color2);
            }
        SDL_Delay(game.gui->battleSpeed);
        updateScreen(game, game.gui->surfaces().screen, 0, 0, screenWidth(*game.gui), screenHeight(*game.gui));
    }
}
void drawBattleImages(GuiContext& game, const BattleSceneImage& scene, int cameraX, int cameraY,
    int movingActor = -1, int movingFace = 0, int fade = 0)
{
    const auto& images = scene.actors;
    prepareBattleMap(game, scene);
    loadBfieldPart(game, cameraX, cameraY);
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
        drawBattleActorImage(game, images[actor], p.x, p.y, cameraX, cameraY,
            actor == movingActor ? movingFace : images[actor].actor.Face, 0, alpha, alpha * 256 + 75);
    }
    std::vector<TBattleRole> progress;
    for (const auto& image : images) progress.push_back(image.actor);
    drawProgress(game, progress, scene.progress);
    updateScreen(game, game.gui->surfaces().screen, 0, 0, screenWidth(*game.gui), screenHeight(*game.gui));
}
void playBattleMovement(GuiContext& game, const BattleMovementEvent& movement)
{
    if (movement.path.empty()) return;
    TPosition previous = movement.path.front();
    for (size_t step = 1; step < movement.path.size(); ++step)
    {
        const auto p = movement.path[step];
        const int face = p.x > previous.x ? 3 : p.x < previous.x ? 0 : p.y < previous.y ? 2 : 1;
        checkBasicEvent(game);
        drawBattleImages(game, movement.scene, p.x, p.y, movement.actor, face);
        SDL_Delay(game.gui->battleSpeed);
        previous = p;
    }
}
}

void driveGuiGameStep(GuiContext& game)
{
    if (game.view.state.battleControl.has_value())
    {
        SDL_PollEvent(&game.gui->event);
        checkBasicEvent(game);
        if (game.gui->battleAutoEscapePressed || game.gui->event.key.key == SDLK_ESCAPE || game.gui->event.button.button == SDL_BUTTON_RIGHT)
        {
            game.owner.beginAction(InterruptBattleAutoAction{});
            game.gui->battleAutoEscapePressed = false;
            game.gui->event.key.key = 0;
            game.gui->event.button.button = 0;
        }
    }
    const auto pending = game.owner.pendingDecision();
    if (answerGuiScriptInput(game)) {}
    else if (const auto* roster = std::get_if<BattleRosterDecision>(&pending))
    {
        const auto result = game.owner.beginAction(AnswerBattleRoster{roster->id, selectTeamMembers(game)});
    }
    else if (const auto* turn = std::get_if<BattleCommandDecision>(&pending))
    {
        redraw(game);
        const auto command = selectGuiBattleCommand(game, turn->actor);
        const auto result = game.owner.beginAction(SubmitBattleAction{turn->id, command});
    }
    else
    {
        auto advanced = game.owner.advanceAutomatic({1});
        playGuiGameEvents(game, advanced.events);
    }
    playGuiGameEvents(game);
}

bool answerGuiScriptInput(GuiContext& game)
{
    const auto pending = game.owner.pendingDecision();
    if (const auto* decision = std::get_if<ScriptChoiceDecision>(&pending))
    {
        if (decision->effect == ScriptChoiceEffect::StoreKey)
        {
            int key = waitAnyKey(game);
            switch (key)
            {
            case SDLK_LEFT: key = 154; break;
            case SDLK_RIGHT: key = 156; break;
            case SDLK_UP: key = 158; break;
            case SDLK_DOWN: key = 152; break;
            default: key = static_cast<int16_t>(key); break;
            }
            game.owner.beginAction(AnswerScriptKey{decision->id, key});
            return true;
        }
        int index = commonMenu(game, game.gui->centerX - 120, game.gui->centerY - 50, 240, decision->options);
        game.owner.beginAction(AnswerScriptChoice{decision->id, index});
    }
    else if (const auto* decision = std::get_if<ScriptNumberDecision>(&pending))
    {
        int number = enterNumber(game, decision->minimum, decision->maximum, game.gui->centerX, game.gui->centerY - 100, decision->initial);
        game.owner.beginAction(AnswerScriptNumber{decision->id, number});
    }
    else if (const auto* decision = std::get_if<ScriptTextDecision>(&pending))
    {
        drawTextWithRect(game, decision->title, game.gui->centerX - 133, game.gui->centerY - 30, 266, colColor(game, 0x21), colColor(game, 0x23));
        std::string text = decision->initial;
        bool accepted = enterString(game, text, game.gui->centerX - 43, game.gui->centerY + 10, 86, 20);
        game.owner.beginAction(AnswerScriptText{decision->id, text, !accepted});
    }
    else if (const auto* decision = std::get_if<ScriptAimDecision>(&pending))
    {
        const auto request = *decision;
        GuiBattleAimResult result{false, request.originX, request.originY};
        {
            GuiBattleAim aim{request.actor, request.originX, request.originY, request.range};
            std::memcpy(aim.selection.distance, game.view.state.battleField[3], sizeof(aim.selection.distance));
            result = selectGuiBattleAim(game, aim);
        }
        game.owner.beginAction(AnswerScriptAim{request.id, result.x, result.y, !result.accepted});
    }
    else return false;
    return true;
}

void playGuiGameEvents(GuiContext& game)
{
    auto events = game.owner.advanceAutomatic({0}).events;
    playGuiGameEvents(game, events);
}

void playGuiGameEvents(GuiContext& game, const std::vector<PresentationEvent>& events)
{
    for (const auto& value : events)
        std::visit([&](const auto& cue) {
            using T = std::decay_t<decltype(cue)>;
            if constexpr (std::is_same_v<T, DialogueEvent>) playDialogue(game, cue.text, cue.head, cue.mode);
            else if constexpr (std::is_same_v<T, PartySkillEffectEvent>)
            {
                {
                    redraw(game);
                    drawRectangle(game, game.gui->surfaces().screen, 115, 98, 155, cue.skill == PartySkill::Medicine ? 76 : 51, 0, colColor(game, 255), 30);
                    drawBig5ShadowText(game, cue.role.Name, 120, 100, colColor(game, 0x21), colColor(game, 0x23));
                    drawShadowText(game, cue.skill == PartySkill::Medicine ? "增加生命" : "減少中毒", 120, 125, colColor(game, 5), colColor(game, 7));
                    drawEngShadowText(game, std::format("{:4d}", cue.amount), 220, 125, colColor(game, 0x64), colColor(game, 0x66));
                    if (cue.skill == PartySkill::Medicine)
                    {
                        drawShadowText(game, "減少受傷", 120, 150, colColor(game, 5), colColor(game, 7));
                        drawEngShadowText(game, std::format("{:4d}", cue.injury), 220, 150, colColor(game, 0x64), colColor(game, 0x66));
                    }
                    showSimpleStatus(game, cue.role, 350, 50);
                    updateAllScreen(game);
                    waitAnyKey(game);
                    redraw(game);
                }
            }
            else if constexpr (std::is_same_v<T, ItemChangeEvent>) playItemChange(game, cue);
            else if constexpr (std::is_same_v<T, ScreenFadeEvent>) playScreenFade(game, cue.out);
            else if constexpr (std::is_same_v<T, MusicEvent>) game.gui->audio.playMusic(cue.track, -1);
            else if constexpr (std::is_same_v<T, SoundEvent>) game.gui->audio.playAttackSound(cue.sound, 0);
            else if constexpr (std::is_same_v<T, DelayEvent>) SDL_Delay(std::max(0, cue.milliseconds));
            else if constexpr (std::is_same_v<T, PaletteWriteEvent>)
            {
                if (cue.offset >= 0 && cue.offset + 1 < sizeof(game.gui->aCol))
                    for (auto* palette : {game.gui->aCol, game.gui->aCol1, game.gui->aCol2})
                        std::memcpy(palette + cue.offset, &cue.value, sizeof(uint16_t));
            }
            else if constexpr (std::is_same_v<T, ScriptTextEvent>)
            {
                drawShadowText(game, cue.text, cue.x, cue.y, colColor(game, cue.foreground), colColor(game, cue.background));
                if (cue.update) updateAllScreen(game);
            }
            else if constexpr (std::is_same_v<T, ScriptRectangleEvent>) drawRectangle(game, game.gui->surfaces().screen, cue.x, cue.y, cue.width, cue.height, 0, colColor(game, 255), 50);
            else if constexpr (std::is_same_v<T, ScriptPictureEvent>)
            {
                if (cue.kind == 0)
                {
                    if (cue.world) drawMPic(game, cue.picture / 2, cue.x, cue.y);
                    else drawSPic(game, cue.picture / 2, cue.x, cue.y, 0, 0, screenWidth(*game.gui), screenHeight(*game.gui));
                }
                else if (cue.kind == 1) drawHeadPic(game, cue.picture, cue.x, cue.y);
                else if (cue.kind == 2) displayImage(game, std::format("{}pic/{}.png", game.view.content.appPath, cue.picture).c_str(), cue.x, cue.y);
                updateAllScreen(game);
            }
            else if constexpr (std::is_same_v<T, ScriptNoticeEvent>) playScriptNotice(game, cue);
            else if constexpr (std::is_same_v<T, ExtendedDialogueEvent>) playExtendedDialogue(game, cue);
            else if constexpr (std::is_same_v<T, EndingEvent>) playEnding(game, cue);
            else if constexpr (std::is_same_v<T, SceneAnimationEvent>) playSceneAnimation(game, cue);
            else if constexpr (std::is_same_v<T, GameOverEvent>)
            {
                {
                    redraw(game);
                    drawShadowText(game, " 勝敗乃兵家常事，但是……", game.gui->centerX - 120, 340, colColor(game, 255), colColor(game, 255));
                    drawShadowText(game, " 地球上又多了一失蹤人口", game.gui->centerX - 110, 370, colColor(game, 255), colColor(game, 255));
                    updateScreen(game, game.gui->surfaces().screen, 0, 0, screenWidth(*game.gui), screenHeight(*game.gui));
                    waitAnyKey(game);
                }
            }
            else if constexpr (std::is_same_v<T, ScriptInstructionEvent>)
            {
            }
            else if constexpr (std::is_same_v<T, SceneEnteredEvent>)
            {
                initialScene(game); drawScene(game); showSceneName(game, cue.scene);
            }
            else if constexpr (std::is_same_v<T, IntroductionEvent>) showIntroduction(game, cue.text);
            else if constexpr (std::is_same_v<T, BattleMovementEvent>) playBattleMovement(game, cue);
            else if constexpr (std::is_same_v<T, BattleActionAnimationEvent>) playBattleAction(game, cue);
            else if constexpr (std::is_same_v<T, BattleEffectEvent>) playBattleEffect(game, cue);
            else if constexpr (std::is_same_v<T, BattleNumbersEvent>) playBattleNumbers(game, cue);
            else if constexpr (std::is_same_v<T, BattleCommandResolvedEvent>)
            {
            }
            else if constexpr (std::is_same_v<T, BattleCaptionEvent>)
            {
                {
                    drawBattleSnapshot(game, cue.scene);
                    const int length = drawLength(cue.text);
                    drawTextWithRectNoUpdate(game, cue.text, game.gui->centerX - length * 5, game.gui->centerY - 150, length * 10 + 7,
                        colColor(game, 0x14), colColor(game, 0x16));
                    updateScreen(game, game.gui->surfaces().screen, 0, 0, screenWidth(*game.gui), screenHeight(*game.gui));
                    SDL_Delay(500);
                }
            }
            else if constexpr (std::is_same_v<T, BattleActorReadyEvent>)
            {
                {
                    drawBattleSnapshot(game, cue.scene);
                    showSimpleStatus(game, cue.scene.actors[cue.actor].role, game.gui->centerX + 100, 50);
                    updateScreen(game, game.gui->surfaces().screen, 0, 0, screenWidth(*game.gui), screenHeight(*game.gui));
                    SDL_Delay(450);
                }
            }
            else if constexpr (std::is_same_v<T, BattleStartedEvent>) playBattleStarted(game, cue);
            else if constexpr (std::is_same_v<T, RoleProgressEvent>) playRoleProgress(game, cue);
            else if constexpr (std::is_same_v<T, BattleFinishedEvent>)
            {
                {
                    game.gui->bHead.clear();
                    game.gui->event.key.key = 0;
                    game.gui->event.button.button = 0;
                    game.gui->audio.stopMusic();
                    game.gui->audio.playMusic(cue.music >= 0 ? cue.music : game.gui->previousBattleMusic, -1);
                }
            }
            else if constexpr (std::is_same_v<T, BattleProgressEvent>)
            {
                {
                    drawBattleSnapshot(game, cue.scene);
                    updateScreen(game, game.gui->surfaces().screen, 0, 0, screenWidth(*game.gui), screenHeight(*game.gui));
                    SDL_Delay(5);
                    checkBasicEvent(game);
                }
            }
            else if constexpr (std::is_same_v<T, BattleDeathsEvent>)
            {
                    for (int fade = 0; fade <= 100; fade += 5)
                    {
                        checkBasicEvent(game);
                        drawBattleImages(game, cue.scene, cue.scene.cameraX, cue.scene.cameraY, -1, 0, fade);
                        SDL_Delay(game.gui->battleSpeed / 2);
                    }
            }
            else if constexpr (std::is_same_v<T, SceneRefreshEvent>)
            {
                initialScene(game, 0);
                if (game.gui->worldAnimationEnabled * game.gui->sceneAnimationMode == 0) { redraw(game); updateScreen(game, game.gui->surfaces().screen, 0, 0, screenWidth(*game.gui), screenHeight(*game.gui)); }
            }
        }, value);
}

namespace
{
void showGuiCommandRejection(GuiContext& game, const ActionResult& outcome)
{
    if (outcome.accepted) return;
    drawTextWithRect(game, outcome.reason, 80, 230, 560, colColor(game, 0x64), colColor(game, 0x66));
    waitAnyKey(game);
}
int chooseGuiPartyMember(GuiContext& game, const std::vector<PartyMemberChoice>& members, const std::string& title,
    int16_t TRole::*primary = nullptr, int16_t TRole::*secondary = nullptr, int16_t TRole::*tertiary = nullptr)
{
    if (members.empty()) return -1;
    redraw(game);
    drawTextWithRect(game, title, 80, 30, std::max(132, drawLength(title) * 10 + 6), colColor(game, 0x21), colColor(game, 0x23));
    std::vector<std::string> options;
    for (const auto& member : members)
    {
        auto line = member.name;
        for (auto field : {primary, secondary, tertiary})
            if (field) line += std::format(" {:4d}", game.view.state.roles[member.role].*field);
        options.push_back(std::move(line));
    }
    const int index = commonMenu(game, 80, 65, 280, options);
    return index >= 0 && index < static_cast<int>(members.size()) ? members[index].role : -1;
}
bool confirmGuiItem(GuiContext& game, const std::string& title)
{
    redraw(game);
    drawTextWithRect(game, title, 80, 30, 400, colColor(game, 5), colColor(game, 7));
    const std::string options[]{"取消", "繼續"};
    return commonMenu(game, 80, 65, 45, options) == 1;
}
}
ActionResult useGuiItem(GuiContext& game, int item)
{
    const auto choices = queryItemUse(game.view, item);
    if (!choices.availability.accepted) { showGuiCommandRejection(game, choices.availability); return choices.availability; }
    UseItemAction action{item};
    if (choices.requiresReplacement)
    {
        if (!confirmGuiItem(game, choices.type == 1 ? "此物品正有人裝備，是否繼續？" : "此秘笈正有人修煉，是否繼續？"))
            return {true, ActionStatus::Canceled, {}};
        action.replaceExisting = true;
    }
    if (choices.needsRecipient)
    {
        std::vector<PartyMemberChoice> members;
        for (const auto& recipient : choices.recipients) if (recipient.eligibility.accepted) members.push_back(recipient.member);
        const auto name = cp950toutf8(game.view.state.items[item].Name, sizeof(game.view.state.items[item].Name));
        const auto prompt = choices.type == 1 ? "誰要裝備 " : choices.type == 2 ? "誰要修煉 " : "誰要服用 ";
        action.recipient = chooseGuiPartyMember(game, members, prompt + name);
        if (action.recipient < 0) return {true, ActionStatus::Canceled, {}};
        const auto recipient = std::find_if(choices.recipients.begin(), choices.recipients.end(),
            [&](const auto& entry) { return entry.member.role == action.recipient; });
        if (recipient->requiresTransformation)
        {
            if (!confirmGuiItem(game, "是否自宮？")) return {true, ActionStatus::Canceled, {}};
            action.acceptTransformation = true;
        }
    }
    const auto result = game.owner.beginAction(action);
    showGuiCommandRejection(game, result);
    while (hasAutomaticWork(game.view.state) || needsGameInput(game.view.state)) driveGuiGameStep(game);
    playGuiGameEvents(game);
    return result;
}
ActionResult useGuiPartySkill(GuiContext& game, PartySkill skill)
{
    const auto choices = queryPartySkill(game.view, skill);
    if (!choices.availability.accepted) { showGuiCommandRejection(game, choices.availability); return choices.availability; }
    const int actor = chooseGuiPartyMember(game, choices.members, skill == PartySkill::Medicine ? "隊員醫療能力" : "隊員解毒能力",
        skill == PartySkill::Medicine ? &TRole::Medicine : &TRole::MedPoi);
    if (actor < 0) return {true, ActionStatus::Canceled, {}};
    const int recipient = chooseGuiPartyMember(game, choices.members, skill == PartySkill::Medicine ? "生命/受傷" : "隊員中毒程度",
        skill == PartySkill::Medicine ? &TRole::CurrentHP : &TRole::Poison,
        skill == PartySkill::Medicine ? &TRole::MaxHP : nullptr, skill == PartySkill::Medicine ? &TRole::Hurt : nullptr);
    if (recipient < 0) return {true, ActionStatus::Canceled, {}};
    const auto result = game.owner.beginAction(UsePartySkillAction{skill, actor, recipient});
    showGuiCommandRejection(game, result);
    playGuiGameEvents(game);
    return result;
}

} // namespace kysppc
