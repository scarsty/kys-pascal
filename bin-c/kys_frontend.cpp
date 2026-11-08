#include "kys_gui_resources.h"
#include "kys_battle_gui.h"
#include "kys_gui_context.h"
#include "kys_frontend.h"
#include "kys_content_io.h"
#include "kys_draw.h"
#include "kys_audio.h"
#include "kys_assets.h"
#include "kys_engine_draw.h"
#include "kys_gui_utils.h"
#include "kys_gui_exploration.h"
#include "kys_save.h"
#include <algorithm>
#include <cstdlib>
#include <cstdio>
#include <format>

namespace kysppc
{

int visualRandom() { return std::rand(); }

int GuiRenderer::screenWidth()
{
    return gui->surfaces().screen ? gui->surfaces().screen->w : preferences.centerX * 2;
}

int GuiRenderer::screenHeight()
{
    return gui->surfaces().screen ? gui->surfaces().screen->h : preferences.centerY * 2;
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

} // namespace kysppc
