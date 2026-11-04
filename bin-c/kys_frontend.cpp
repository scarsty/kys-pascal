#include "kys_battle_gui.h"
#include "kys_runtime.h"
#include "kys_frontend.h"
#include "kys_script_gui.h"
#include "kys_type.h"
#include "kys_draw.h"
#include "kys_main.h"
#include "kys_engine.h"
#include "kys_event.h"
#include "kys_script.h"
#include "kys_character.h"
#include "kys_battle.h"
#include "kys_battle_control.h"
#include "kys_save.h"
#include "kys_native_save.h"
#include <algorithm>
#include <cstdlib>
#include <cstdio>
#include <format>

std::filesystem::path GuiGameSlotPath(const GameRuntime& game, int slot)
{
#ifdef __EMSCRIPTEN__
    const std::filesystem::path directory = "/persist";
#else
    const auto directory = std::filesystem::path(game.content.AppPath) / "save";
#endif
    return directory / ("r" + std::to_string(slot) + ".kys-save");
}
std::filesystem::path GuiGameSlotDisplayPath(const GameRuntime& game, int slot)
{
    const auto current = GuiGameSlotPath(game, slot);
    return std::filesystem::exists(current) ? current : std::filesystem::path(game.content.AppPath) / "save" / ("r" + std::to_string(slot) + ".grp");
}
ActionResult SaveGuiGameSlot(GameRuntime& game, int slot)
{
    if (slot < 1 || slot > 11) return RejectAction("Invalid save slot");
    try
    {
        GameSaveStore store(GuiGameSlotPath(game, slot).parent_path(), false);
        return store.checkpoint(game, "r" + std::to_string(slot), false).outcome;
    }
    catch (const std::runtime_error& error) { return RejectAction(error.what()); }
}
ActionResult LoadGuiGameSlot(GameRuntime& game, int slot)
{
    if (slot < 1 || slot > 11) return RejectAction("Invalid save slot");
    try
    {
        const auto path = GuiGameSlotPath(game, slot);
        if (!std::filesystem::exists(path))
        {
            const auto imported = ReadNativeGameSave(game, slot);
            return RestoreGameSave(game, imported);
        }
        GameSaveStore store(path.parent_path(), false);
        return store.checkpoint(game, "r" + std::to_string(slot), true).outcome;
    }
    catch (const std::runtime_error& error) { return RejectAction(error.what()); }
}

int GameRandom(GameRuntime& game)
{
    game.state.GameRandomState = game.state.GameRandomState * 1664525u + 1013904223u;
    return static_cast<int>(game.state.GameRandomState >> 1);
}

void SeedGameRandom(GameRuntime& game, uint32_t seed) { game.state.GameRandomState = seed; }

int VisualRandom() { return std::rand(); }

int ScreenWidth() { return screen ? screen->w : CENTER_X * 2; }

int ScreenHeight() { return screen ? screen->h : CENTER_Y * 2; }

bool HasLegacyFrontend(const GameRuntime& game) { return game.frontend != nullptr; }

namespace
{
void SelectModeColor(GameRuntime& game, int mode, uint32_t& color1, uint32_t& color2, std::string& str)
{
    switch (mode)
    {
    case 0:
        color1 = ColColor(game, 0x10);
        color2 = ColColor(game, 0x14);
        str = "-%d";
        break;
    case 1:
        color1 = ColColor(game, 0x50);
        color2 = ColColor(game, 0x53);
        str = "-%d";
        break;
    case 2:
        color1 = ColColor(game, 0x30);
        color2 = ColColor(game, 0x32);
        str = "+%d";
        break;
    case 3:
        color1 = ColColor(game, 0x07);
        color2 = ColColor(game, 0x05);
        str = "+%d";
        break;
    case 4:
        color1 = ColColor(game, 0x91);
        color2 = ColColor(game, 0x93);
        str = "-%d";
        break;
    default:
        color1 = ColColor(game, 0x10);
        color2 = ColColor(game, 0x14);
        str = "-%d";
        break;
    }
}

int previousBattleMusic = -1;
void PlayScreenFade(GameRuntime& game, bool out)
{
    if (game.frontend) return;
    if (!out) InitialScene(game, 0);
    for (int step = 0; step <= 5; ++step)
    {
        if (!out) Redraw(game);
        DrawRectangleWithoutFrame(game, screen, 0, 0, ScreenWidth(), ScreenHeight(), 0, out ? step * 20 : 100 - step * 20);
        UpdateScreen(game, screen, 0, 0, ScreenWidth(), ScreenHeight());
    }
}
void PlayItemChange(GameRuntime& game, const ItemChangeEvent& change)
{
    if (game.frontend)
    {
        game.frontend->text(std::format("item {} {} {:+d}", change.item, change.name, change.amount));
        return;
    }
    const int x = change.inBattle ? 190 : CENTER_X;
    DrawRectangle(game, screen, x - 85, 98, 170, 76, 0, ColColor(game, 255), 50);
    DrawShadowText(game, change.amount >= 0 ? "得到物品" : "失去物品", x - 80, 100, ColColor(game, 0x21), ColColor(game, 0x23));
    DrawShadowText(game, change.name, x - 80, 125, ColColor(game, 0x05), ColColor(game, 0x07));
    DrawShadowText(game, "數量", x - 80, 150, ColColor(game, 0x64), ColColor(game, 0x66));
    DrawEngShadowText(game, std::format(" {:5d}", change.amount), x, 150, ColColor(game, 0x64), ColColor(game, 0x66));
    UpdateScreen(game, screen, 0, 0, ScreenWidth(), ScreenHeight());
    WaitAnyKey(game);
    Redraw(game);
    UpdateScreen(game, screen, 0, 0, ScreenWidth(), ScreenHeight());
}
void PlayBattleStarted(GameRuntime& game, const BattleStartedEvent& started)
{
    if (game.frontend) return;
    PlayScreenFade(game, true);
    InitialBFieldImage(game);
    previousBattleMusic = NowMusic;
    StopMP3(game);
    PlayMP3(game, started.music, -1);
    if (started.progress) BHead.resize(started.actors.size());
    for (size_t actor = 0; actor < started.actors.size(); ++actor)
    {
        const int head = started.actors[actor].role.HeadNum;
        if (started.progress)
        {
            if (!HeadSurface[head]) HeadSurface[head] = LoadSurfaceFromFile(std::format("{}head/{}.png", game.content.AppPath, head));
            BHead[actor] = HeadSurface[head];
            if (!BHead[actor])
            {
                BHead[actor] = SDL_CreateSurface(56, 71, SDL_GetPixelFormatForMasks(32, RMask, GMask, BMask, AMask));
                SDL_FillSurfaceRect(BHead[actor], nullptr, 1);
                SDL_SetSurfaceColorKey(BHead[actor], true, 1);
                DrawHeadPic(game, head, 0, 0, BHead[actor]);
            }
        }
        const auto path = std::format("{}fight/fight{:03d}", game.content.AppPath, head);
        FPicAmount = LoadIdxGrp(game, path + ".idx", path + ".grp", FIdx[head], FPic[head]);
    }
}
void PlayRoleProgress(GameRuntime& game, const RoleProgressEvent& progress)
{
    if (game.frontend)
    {
        game.frontend->text(std::format("role {} progress {} {} {}", progress.roleId,
            static_cast<int>(progress.kind), progress.amount, progress.item));
        return;
    }
    Redraw(game);
    RecordFreshScreen(game, 0, 0, ScreenWidth(), ScreenHeight());
    if (progress.kind == RoleProgressKind::Level)
    {
        ShowStatus(game, progress.roleId, progress.role, 97, 65);
        DrawTextWithRect(game, "昇級", 58, CENTER_Y - 150, 46, ColColor(game, 0x23), ColColor(game, 0x21));
    }
    else if (progress.kind == RoleProgressKind::Experience)
    {
        ShowSimpleStatus(game, progress.role, 100, 50);
        DrawRectangle(game, screen, 100, 235, 145, 25, 0, ColColor(game, 255), 50);
        DrawShadowText(game, "得經驗", 103, 237, ColColor(game, 0x23), ColColor(game, 0x21));
        DrawEngShadowText(game, std::format("{:5d}", progress.amount), 188, 237, ColColor(game, 0x66), ColColor(game, 0x64));
    }
    else
    {
        ShowSimpleStatus(game, progress.role, 440, 50);
        const auto title = progress.kind == RoleProgressKind::Practice ? std::format("{} 練成{}次", progress.item, progress.amount)
            : progress.kind == RoleProgressKind::Consumed ? std::format("服用 {}", progress.item)
            : std::format("製藥成功 {} 數量{}", progress.item, progress.amount);
        DrawTextWithRect(game, title, 40, 70, std::max(320, DrawLength(title) * 10 + 6), ColColor(game, 0x21), ColColor(game, 0x23));
        if (progress.before)
        {
            static const char* labels[]{"生命", "生命最大值", "中毒", "體力", "內力門路", "內力", "內力最大值",
                "攻擊", "輕功", "防禦", "醫療", "用毒", "解毒", "抗毒", "拳掌", "御劍", "耍刀", "特殊", "暗器", "武學", "品德", "左右互搏", "帶毒", "受傷"};
            int row = 0;
            for (size_t field = 0; field < std::size(ItemEffectRoleFields); ++field)
            {
                const int delta = progress.role.Data[ItemEffectRoleFields[field]] - progress.before->Data[ItemEffectRoleFields[field]];
                if (!delta) continue;
                const auto line = std::format("{} {:+d}", labels[field], delta);
                DrawShadowText(game, line, 43 + (row / 12) * 195, 110 + (row % 12) * 22, ColColor(game, 0x64), ColColor(game, 0x66));
                ++row;
            }
            if (!row) DrawShadowText(game, "未增加屬性", 43, 110, ColColor(game, 5), ColColor(game, 7));
        }
    }
    UpdateScreen(game, screen, 0, 0, ScreenWidth(), ScreenHeight());
    if (progress.acknowledge) WaitAnyKey(game);
    else SDL_Delay(500);
}
void DrawBattleSnapshot(GameRuntime& game, const BattleSceneImage& scene, int actionActor = -1, int actionFrame = -1,
    const BattleEffectEvent* effect = nullptr, int effectFrame = 0, int minimumDelay = 0)
{
    LoadBfieldPart(game, scene.cameraX, scene.cameraY);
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
        const auto pos = GetPositionOnScreen(x, y, scene.cameraX, scene.cameraY);
        if (actor >= 0)
        {
            const auto& image = scene.actors[actor];
            bool flash = false;
            if (effect && delays[x][y] > 0)
                flash = effect->forTeam ? image.actor.Team == scene.actors[effect->actor].actor.Team
                    : image.actor.Team != scene.actors[effect->actor].actor.Team;
            const int mix = flash ? 10 + VisualRandom() % 40 : 0;
            if (actor == actionActor && actionFrame >= 0)
                DrawFPic(game, image.role.HeadNum, actionFrame, pos.x, pos.y, 0, 75, CalBlock(x, y), 0, 0);
            else if (effect && actor == effect->actor && image.actor.Pic > 0)
                DrawFPic(game, image.role.HeadNum, image.actor.Pic, pos.x, pos.y, 0, 75, CalBlock(x, y), 0xFFFFFFFF, mix);
            else DrawBattleActorImage(game, image, x, y, scene.cameraX, scene.cameraY, image.actor.Face, 0xFFFFFFFF, mix, 75);
        }
        if (effect && delays[x][y] > 0)
        {
            const int frame = effectFrame + minimumDelay - delays[x][y];
            int begin = 0;
            for (int index = 0; index < effect->effect; ++index) begin += game.content.EffectList[index];
            if (frame >= begin && frame < begin + game.content.EffectList[effect->effect])
                DrawEPic(game, frame, pos.x, pos.y, 0, 25, CalBlock(x, y), 0, 0);
        }
    }
    std::vector<TBattleRole> progress;
    for (const auto& image : scene.actors) progress.push_back(image.actor);
    DrawProgress(game, progress);
}
void PlayBattleAction(GameRuntime& game, const BattleActionAnimationEvent& action)
{
    if (game.frontend) return;
    for (int frame = action.begin; frame <= action.end; ++frame)
    {
        CheckBasicEvent(game);
        DrawBattleSnapshot(game, action.scene, action.actor, frame);
        if (frame == action.soundAt && action.sound >= 0) PlaySoundA(game, action.sound, 0);
        UpdateScreen(game, screen, 0, 0, ScreenWidth(), ScreenHeight());
        SDL_Delay(BATTLE_SPEED);
    }
}
void PlayBattleEffect(GameRuntime& game, const BattleEffectEvent& effect)
{
    if (game.frontend) return;
    int minimum = 1000, maximum = 0, begin = 0;
    for (const auto& cell : effect.cells) { minimum = std::min(minimum, cell.delay); maximum = std::max(maximum, cell.delay); }
    for (int index = 0; index < effect.effect; ++index) begin += game.content.EffectList[index];
    const auto aim = GetPositionOnScreen(effect.scene.aimX, effect.scene.aimY, CENTER_X, CENTER_Y);
    const auto camera = GetPositionOnScreen(effect.scene.cameraX, effect.scene.cameraY, CENTER_X, CENTER_Y);
    PlaySound(game, effect.effect, 0, aim.x - camera.x, camera.y - aim.y,
        -((effect.scene.aimX + effect.scene.aimY) - (effect.scene.cameraX + effect.scene.cameraY)) * 9);
    const int end = begin + game.content.EffectList[effect.effect] - 1;
    // The original loop draws once even when no effect cell is selected.
    for (int frame = begin; frame <= std::max(begin, end + maximum - minimum); ++frame)
    {
        CheckBasicEvent(game);
        DrawBattleSnapshot(game, effect.scene, -1, -1, &effect, frame, minimum);
        UpdateScreen(game, screen, 0, 0, ScreenWidth(), ScreenHeight());
        SDL_Delay(BATTLE_SPEED);
    }
}
void PlayBattleNumbers(GameRuntime& game, const BattleNumbersEvent& numbers)
{
    if (game.frontend) return;
    uint32_t color1, color2;
    std::string format;
    SelectModeColor(game, numbers.mode, color1, color2, format);
    for (int frame = 0; frame <= 10; ++frame)
    {
        CheckBasicEvent(game);
        DrawBattleSnapshot(game, numbers.scene);
        for (const auto& image : numbers.scene.actors)
            if (image.actor.ShowNumber > 0)
            {
                char text[32];
                std::snprintf(text, sizeof(text), format.c_str(), image.actor.ShowNumber);
                const auto pos = GetPositionOnScreen(image.actor.X, image.actor.Y, numbers.scene.cameraX, numbers.scene.cameraY);
                DrawEngShadowText(game, text, pos.x - 10, pos.y - 40 - frame * 2, color1, color2);
            }
        SDL_Delay(BATTLE_SPEED);
        UpdateScreen(game, screen, 0, 0, ScreenWidth(), ScreenHeight());
    }
}
void DrawBattleImages(GameRuntime& game, const std::vector<BattleActorImage>& images, int cameraX, int cameraY,
    int movingActor = -1, int movingFace = 0, int fade = 0)
{
    LoadBfieldPart(game, cameraX, cameraY);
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
        DrawBattleActorImage(game, images[actor], p.x, p.y, cameraX, cameraY,
            actor == movingActor ? movingFace : images[actor].actor.Face, 0, alpha, alpha * 256 + 75);
    }
    std::vector<TBattleRole> progress;
    for (const auto& image : images) progress.push_back(image.actor);
    DrawProgress(game, progress);
    UpdateScreen(game, screen, 0, 0, ScreenWidth(), ScreenHeight());
}
void PlayBattleMovement(GameRuntime& game, const BattleMovementEvent& movement)
{
    if (game.frontend || movement.path.empty()) return;
    TPosition previous = movement.path.front();
    for (size_t step = 1; step < movement.path.size(); ++step)
    {
        const auto p = movement.path[step];
        const int face = p.x > previous.x ? 3 : p.x < previous.x ? 0 : p.y < previous.y ? 2 : 1;
        CheckBasicEvent(game);
        DrawBattleImages(game, movement.actors, p.x, p.y, movement.actor, face);
        SDL_Delay(BATTLE_SPEED);
        previous = p;
    }
}
}

void DriveLegacyGameStep(GameRuntime& game)
{
    if (game.state.battleControl && !game.frontend)
    {
        SDL_PollEvent(&event);
        CheckBasicEvent(game);
        if (BattleAutoEscapePressed || event.key.key == SDLK_ESCAPE || event.button.button == SDL_BUTTON_RIGHT)
        {
            InterruptBattleAuto(game);
            BattleAutoEscapePressed = false;
            event.key.key = 0;
            event.button.button = 0;
        }
    }
    if (AnswerLegacyScriptInput(game)) {}
    else if (const auto roster = QueryBattleRoster(game))
    {
        const auto result = SubmitBattleRoster(game, {roster->id, SelectTeamMembers(game)});
        if (game.frontend) game.frontend->commandResult(result);
    }
    else if (game.state.battleControl && game.state.battleControl->stage == BattleControlStage::Command)
    {
        const auto turn = *game.state.battleControl;
        Redraw(game);
        const auto command = game.frontend ? game.frontend->battleCommand(game, turn.actor) : SelectGuiBattleCommand(game, turn.actor);
        const auto result = SubmitBattleCommand(game, {turn.decision, command});
        if (game.frontend) game.frontend->commandResult(result);
    }
    else AdvanceGameOperation(game);
    PlayLegacyGameEvents(game);
}

bool AnswerLegacyScriptInput(GameRuntime& game)
{
    const auto& continuation = game.state.scriptContinuation;
    if (const auto& decision = continuation.decision)
    {
        if (decision->effect == ScriptChoiceEffect::StoreKey && !game.frontend)
        {
            int key = WaitAnyKey(game);
            switch (key)
            {
            case SDLK_LEFT: key = 154; break;
            case SDLK_RIGHT: key = 156; break;
            case SDLK_UP: key = 158; break;
            case SDLK_DOWN: key = 152; break;
            default: key = static_cast<int16_t>(key); break;
            }
            SubmitScriptAnswer(game, AnswerScriptKey{decision->id, key});
            return true;
        }
        int index = game.frontend ? game.frontend->choose(decision->title, decision->options, decision->cancelAllowed)
            : CommonMenu(game, CENTER_X - 120, CENTER_Y - 50, 240, static_cast<int>(decision->options.size()) - 1, decision->options.data());
        SubmitScriptAnswer(game, AnswerScriptChoice{decision->id, index});
    }
    else if (const auto& decision = continuation.number)
    {
        int number = EnterNumber(game, decision->minimum, decision->maximum, CENTER_X, CENTER_Y - 100, decision->initial);
        SubmitScriptAnswer(game, AnswerScriptNumber{decision->id, number});
    }
    else if (const auto& decision = continuation.text)
    {
        DrawTextWithRect(game, decision->title, CENTER_X - 133, CENTER_Y - 30, 266, ColColor(game, 0x21), ColColor(game, 0x23));
        std::string text = decision->initial;
        bool accepted = EnterString(game, text, CENTER_X - 43, CENTER_Y + 10, 86, 20);
        SubmitScriptAnswer(game, AnswerScriptText{decision->id, text, !accepted});
    }
    else if (const auto& decision = continuation.aim)
    {
        const auto request = *decision;
        GuiBattleAimResult result{false, request.originX, request.originY};
        if (game.frontend) result.accepted = game.frontend->aim(request.actor, request.range, 0, 0, result.x, result.y);
        else
        {
            GuiBattleAim aim{request.actor, request.originX, request.originY, request.range};
            std::memcpy(aim.selection.distance, game.state.BField[3], sizeof(aim.selection.distance));
            result = SelectGuiBattleAim(game, aim);
        }
        SubmitScriptAnswer(game, AnswerScriptAim{request.id, result.x, result.y, !result.accepted});
    }
    else return false;
    return true;
}

void PlayLegacyGameEvents(GameRuntime& game)
{
    auto events = std::move(game.presentationEvents);
    game.presentationEvents.clear();
    for (const auto& value : events)
        std::visit([&](const auto& event) {
            using T = std::decay_t<decltype(event)>;
            if constexpr (std::is_same_v<T, DialogueEvent>) talk_1(game, event.text, event.head, event.mode);
            else if constexpr (std::is_same_v<T, PartySkillEffectEvent>)
            {
                if (game.frontend) game.frontend->text(std::format("{} {} {:+d}",
                    cp950toutf8(event.role.Name, sizeof(event.role.Name)), event.skill == PartySkill::Medicine ? "生命" : "解毒", event.amount));
                else
                {
                    Redraw(game);
                    DrawRectangle(game, screen, 115, 98, 155, event.skill == PartySkill::Medicine ? 76 : 51, 0, ColColor(game, 255), 30);
                    DrawBig5ShadowText(game, event.role.Name, 120, 100, ColColor(game, 0x21), ColColor(game, 0x23));
                    DrawShadowText(game, event.skill == PartySkill::Medicine ? "增加生命" : "減少中毒", 120, 125, ColColor(game, 5), ColColor(game, 7));
                    DrawEngShadowText(game, std::format("{:4d}", event.amount), 220, 125, ColColor(game, 0x64), ColColor(game, 0x66));
                    if (event.skill == PartySkill::Medicine)
                    {
                        DrawShadowText(game, "減少受傷", 120, 150, ColColor(game, 5), ColColor(game, 7));
                        DrawEngShadowText(game, std::format("{:4d}", event.injury), 220, 150, ColColor(game, 0x64), ColColor(game, 0x66));
                    }
                    ShowSimpleStatus(game, event.role, 350, 50);
                    UpdateAllScreen(game);
                    WaitAnyKey(game);
                    Redraw(game);
                }
            }
            else if constexpr (std::is_same_v<T, ItemChangeEvent>) PlayItemChange(game, event);
            else if constexpr (std::is_same_v<T, ScreenFadeEvent>) PlayScreenFade(game, event.out);
            else if constexpr (std::is_same_v<T, MusicEvent>) PlayMP3(game, event.track, -1);
            else if constexpr (std::is_same_v<T, SoundEvent>) PlaySoundA(game, event.sound, 0);
            else if constexpr (std::is_same_v<T, DelayEvent>) SDL_Delay(std::max(0, event.milliseconds));
            else if constexpr (std::is_same_v<T, PaletteWriteEvent>)
            {
                if (event.offset >= 0 && event.offset + 1 < sizeof(ACol))
                    for (auto* palette : {ACol, ACol1, ACol2})
                        std::memcpy(palette + event.offset, &event.value, sizeof(uint16_t));
            }
            else if constexpr (std::is_same_v<T, ScriptTextEvent>)
            {
                DrawShadowText(game, event.text, event.x, event.y, ColColor(game, event.foreground), ColColor(game, event.background));
                if (event.update) UpdateAllScreen(game);
            }
            else if constexpr (std::is_same_v<T, ScriptRectangleEvent>) DrawRectangle(game, screen, event.x, event.y, event.width, event.height, 0, ColColor(game, 255), 50);
            else if constexpr (std::is_same_v<T, ScriptPictureEvent>)
            {
                if (event.kind == 0)
                {
                    if (event.world) DrawMPic(game, event.picture / 2, event.x, event.y);
                    else DrawSPic(game, event.picture / 2, event.x, event.y, 0, 0, ScreenWidth(), ScreenHeight());
                }
                else if (event.kind == 1) DrawHeadPic(game, event.picture, event.x, event.y);
                else if (event.kind == 2) display_img(game, std::format("{}pic/{}.png", game.content.AppPath, event.picture).c_str(), event.x, event.y);
                UpdateAllScreen(game);
            }
            else if constexpr (std::is_same_v<T, ScriptNoticeEvent>) PlayScriptNotice(game, event);
            else if constexpr (std::is_same_v<T, ExtendedDialogueEvent>) PlayExtendedDialogue(game, event);
            else if constexpr (std::is_same_v<T, EndingEvent>) PlayEnding(game, event);
            else if constexpr (std::is_same_v<T, SceneAnimationEvent>) PlaySceneAnimation(game, event);
            else if constexpr (std::is_same_v<T, GameOverEvent>)
            {
                if (game.frontend) game.frontend->text("勝敗乃兵家常事，但是…… 地球上又多了一失蹤人口");
                else
                {
                    Redraw(game);
                    DrawShadowText(game, " 勝敗乃兵家常事，但是……", CENTER_X - 120, 340, ColColor(game, 255), ColColor(game, 255));
                    DrawShadowText(game, " 地球上又多了一失蹤人口", CENTER_X - 110, 370, ColColor(game, 255), ColColor(game, 255));
                    UpdateScreen(game, screen, 0, 0, ScreenWidth(), ScreenHeight());
                    WaitAnyKey(game);
                }
            }
            else if constexpr (std::is_same_v<T, ScriptInstructionEvent>)
            {
                if (game.frontend) game.frontend->instruction(event.script, event.pc, event.opcode);
            }
            else if constexpr (std::is_same_v<T, SceneEnteredEvent>)
            {
                InitialScene(game); DrawScene(game); ShowSceneName(game, event.scene);
            }
            else if constexpr (std::is_same_v<T, IntroductionEvent>) ShowIntroduction(game, event.text);
            else if constexpr (std::is_same_v<T, BattleMovementEvent>) PlayBattleMovement(game, event);
            else if constexpr (std::is_same_v<T, BattleActionAnimationEvent>) PlayBattleAction(game, event);
            else if constexpr (std::is_same_v<T, BattleEffectEvent>) PlayBattleEffect(game, event);
            else if constexpr (std::is_same_v<T, BattleNumbersEvent>) PlayBattleNumbers(game, event);
            else if constexpr (std::is_same_v<T, BattleCommandResolvedEvent>)
            {
                if (game.frontend) game.frontend->battleEffect(event);
            }
            else if constexpr (std::is_same_v<T, BattleCaptionEvent>)
            {
                if (!game.frontend)
                {
                    DrawBattleSnapshot(game, event.scene);
                    const int length = DrawLength(event.text);
                    DrawTextWithRectNoUpdate(game, event.text, CENTER_X - length * 5, CENTER_Y - 150, length * 10 + 7,
                        ColColor(game, 0x14), ColColor(game, 0x16));
                    UpdateScreen(game, screen, 0, 0, ScreenWidth(), ScreenHeight());
                    SDL_Delay(500);
                }
            }
            else if constexpr (std::is_same_v<T, BattleActorReadyEvent>)
            {
                if (!game.frontend)
                {
                    DrawBattleSnapshot(game, event.scene);
                    ShowSimpleStatus(game, event.scene.actors[event.actor].role, CENTER_X + 100, 50);
                    UpdateScreen(game, screen, 0, 0, ScreenWidth(), ScreenHeight());
                    SDL_Delay(450);
                }
            }
            else if constexpr (std::is_same_v<T, BattleStartedEvent>) PlayBattleStarted(game, event);
            else if constexpr (std::is_same_v<T, RoleProgressEvent>) PlayRoleProgress(game, event);
            else if constexpr (std::is_same_v<T, BattleFinishedEvent>)
            {
                if (!game.frontend)
                {
                    BHead.clear();
                    ::event.key.key = 0;
                    ::event.button.button = 0;
                    StopMP3(game);
                    PlayMP3(game, event.music >= 0 ? event.music : previousBattleMusic, -1);
                }
            }
            else if constexpr (std::is_same_v<T, BattleProgressEvent>)
            {
                if (!game.frontend)
                {
                    DrawBField(game, 0);
                    DrawProgress(game, event.actors);
                    UpdateScreen(game, screen, 0, 0, ScreenWidth(), ScreenHeight());
                    SDL_Delay(5);
                    CheckBasicEvent(game);
                }
            }
            else if constexpr (std::is_same_v<T, BattleDeathsEvent>)
            {
                if (!game.frontend)
                    for (int fade = 0; fade <= 100; fade += 5)
                    {
                        CheckBasicEvent(game);
                        DrawBattleImages(game, event.actors, game.state.Bx, game.state.By, -1, 0, fade);
                        SDL_Delay(BATTLE_SPEED / 2);
                    }
            }
            else if constexpr (std::is_same_v<T, SceneRefreshEvent>)
            {
                InitialScene(game, 0);
                if (MMAPAMI * SCENEAMI == 0) { Redraw(game); UpdateScreen(game, screen, 0, 0, ScreenWidth(), ScreenHeight()); }
            }
        }, value);
}

namespace
{
void ShowGuiCommandRejection(GameRuntime& game, const ActionResult& outcome)
{
    if (outcome.accepted) return;
    DrawTextWithRect(game, outcome.reason, 80, 230, 560, ColColor(game, 0x64), ColColor(game, 0x66));
    WaitAnyKey(game);
}
int ChooseGuiPartyMember(GameRuntime& game, const std::vector<PartyMemberChoice>& members, const std::string& title,
    int primary = -1, int secondary = -1, int tertiary = -1)
{
    if (members.empty()) return -1;
    Redraw(game);
    DrawTextWithRect(game, title, 80, 30, std::max(132, DrawLength(title) * 10 + 6), ColColor(game, 0x21), ColColor(game, 0x23));
    std::vector<std::string> options;
    for (const auto& member : members)
    {
        auto line = member.name;
        for (int field : {primary, secondary, tertiary})
            if (field >= 0) line += std::format(" {:4d}", game.state.Rrole[member.role].Data[field]);
        options.push_back(std::move(line));
    }
    const int index = CommonMenu(game, 80, 65, 280, static_cast<int>(options.size()) - 1, options.data());
    return index >= 0 && index < static_cast<int>(members.size()) ? members[index].role : -1;
}
bool ConfirmGuiItem(GameRuntime& game, const std::string& title)
{
    Redraw(game);
    DrawTextWithRect(game, title, 80, 30, 400, ColColor(game, 5), ColColor(game, 7));
    const std::string options[]{"取消", "繼續"};
    return CommonMenu(game, 80, 65, 45, 1, options) == 1;
}
}
ActionResult UseGuiItem(GameRuntime& game, int item)
{
    const auto choices = QueryItemUse(game, item);
    if (!choices.availability.accepted) { ShowGuiCommandRejection(game, choices.availability); return choices.availability; }
    UseItemAction action{item};
    if (choices.requiresReplacement)
    {
        if (!ConfirmGuiItem(game, choices.type == 1 ? "此物品正有人裝備，是否繼續？" : "此秘笈正有人修煉，是否繼續？"))
            return {true, ActionStatus::Canceled, {}};
        action.replaceExisting = true;
    }
    if (choices.needsRecipient)
    {
        std::vector<PartyMemberChoice> members;
        for (const auto& recipient : choices.recipients) if (recipient.eligibility.accepted) members.push_back(recipient.member);
        const auto name = cp950toutf8(game.state.Ritem[item].Name, sizeof(game.state.Ritem[item].Name));
        const auto prompt = choices.type == 1 ? "誰要裝備 " : choices.type == 2 ? "誰要修煉 " : "誰要服用 ";
        action.recipient = ChooseGuiPartyMember(game, members, prompt + name);
        if (action.recipient < 0) return {true, ActionStatus::Canceled, {}};
        const auto recipient = std::find_if(choices.recipients.begin(), choices.recipients.end(),
            [&](const auto& entry) { return entry.member.role == action.recipient; });
        if (recipient->requiresTransformation)
        {
            if (!ConfirmGuiItem(game, "是否自宮？")) return {true, ActionStatus::Canceled, {}};
            action.acceptTransformation = true;
        }
    }
    const auto result = ExecuteItemUse(game, action);
    ShowGuiCommandRejection(game, result);
    while (HasAutomaticWork(game.state) || NeedsGameInput(game.state)) DriveLegacyGameStep(game);
    PlayLegacyGameEvents(game);
    return result;
}
ActionResult UseGuiPartySkill(GameRuntime& game, PartySkill skill)
{
    const auto choices = QueryPartySkill(game, skill);
    if (!choices.availability.accepted) { ShowGuiCommandRejection(game, choices.availability); return choices.availability; }
    const int actor = ChooseGuiPartyMember(game, choices.members, skill == PartySkill::Medicine ? "隊員醫療能力" : "隊員解毒能力",
        skill == PartySkill::Medicine ? 46 : 48);
    if (actor < 0) return {true, ActionStatus::Canceled, {}};
    const int recipient = ChooseGuiPartyMember(game, choices.members, skill == PartySkill::Medicine ? "生命/受傷" : "隊員中毒程度",
        skill == PartySkill::Medicine ? 17 : 20, skill == PartySkill::Medicine ? 18 : -1, skill == PartySkill::Medicine ? 19 : -1);
    if (recipient < 0) return {true, ActionStatus::Canceled, {}};
    const auto result = ExecutePartySkill(game, {skill, actor, recipient});
    ShowGuiCommandRejection(game, result);
    PlayLegacyGameEvents(game);
    return result;
}

void CallEvent(GameRuntime& game, int num)
{
    const auto depth = game.state.scriptContinuation.frames.size();
    PushScriptFrame(game, num);
    while (game.state.scriptContinuation.frames.size() > depth)
    {
        DriveLegacyGameStep(game);
    }
}
