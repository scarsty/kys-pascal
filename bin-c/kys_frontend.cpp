#include "kys_runtime.h"
#include "kys_frontend.h"
#include "kys_type.h"
#include "kys_draw.h"
#include "kys_main.h"
#include "kys_engine.h"
#include "kys_event.h"
#include "kys_script.h"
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
                else if constexpr (std::is_same_v<T, SceneRefreshEvent>)
                {
                    InitialScene(game, 0);
                    if (MMAPAMI * SCENEAMI == 0) { Redraw(game); UpdateScreen(game, screen, 0, 0, ScreenWidth(), ScreenHeight()); }
                }
            }, value);
}
