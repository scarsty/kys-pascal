#include "kys_runtime.h"
#include "kys_frontend.h"
#include "kys_type.h"
#include "kys_draw.h"
#include "kys_main.h"
#include "kys_engine.h"
#include "kys_event.h"
#include "kys_script.h"
#include <algorithm>
#include <cstdlib>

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
    DrawProgress(game);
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
