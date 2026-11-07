#pragma once

#include "kys_battle_image.h"
#include "kys_game.h"
#include <memory>
#include <optional>
#include <string>
#include <variant>
#include <vector>

namespace kysppc
{
struct BattleCommandResolvedEvent
{
    int actor;
    BattleCommand command;
    bool consumable = false;
    std::vector<BattleActorImage> before, after;
};
struct BattleMapImage { int16_t tiles[2][64][64]{}; };
struct BattleSceneImage
{
    int cameraX = 0, cameraY = 0, aimX = 0, aimY = 0;
    std::vector<BattleActorImage> actors;
    int map = -1;
    std::unique_ptr<const BattleMapImage> terrain;
    bool progress = false;
};
struct BattleCaptionEvent { BattleSceneImage scene; std::string text; };
struct BattleActionAnimationEvent
{
    BattleSceneImage scene;
    int actor, begin, end, soundAt, sound;
};
struct BattleEffectCell { int x, y, delay; };
struct BattleEffectEvent
{
    BattleSceneImage scene;
    int actor, effect, forTeam;
    std::vector<BattleEffectCell> cells;
};
struct BattleNumbersEvent { BattleSceneImage scene; int mode; };
struct BattleActorReadyEvent { BattleSceneImage scene; int actor; };
struct BattleMovementEvent
{
    int actor = 0;
    std::vector<TPosition> path;
    BattleSceneImage scene;
};
struct BattleDeathsEvent { BattleSceneImage scene; };
struct BattleProgressEvent { BattleSceneImage scene; };
struct BattleStartedEvent { int battle, music; bool progress; BattleSceneImage scene; };
struct BattleFinishedEvent { int result, music; };
enum class RoleProgressKind { Experience, Level, Practice, Crafted, Consumed };
struct RoleProgressEvent
{
    RoleProgressKind kind;
    int roleId;
    TRole role;
    int amount = 0;
    std::string item;
    std::optional<TRole> before;
    bool acknowledge = true;
};
struct PartySkillEffectEvent { PartySkill skill; int recipient; TRole role; int amount, injury; };
struct DialogueEvent { std::string text; int head = -1, mode = 0; };
struct ScriptInstructionEvent { int script, pc, opcode; };
struct SceneRefreshEvent {};
struct SceneEnteredEvent { int scene; };
struct IntroductionEvent { std::string text; };
struct ItemChangeEvent { int item, amount; std::string name; bool inBattle; };
struct ScreenFadeEvent { bool out; };
struct MusicEvent { int track; };
struct GameOverEvent {};
struct SoundEvent { int sound; };
struct DelayEvent { int milliseconds; };
struct PaletteWriteEvent { int offset, value; };
struct ScriptTextEvent { std::string text; int x, y, foreground, background; bool update = true; };
struct ScriptRectangleEvent { int x, y, width, height; };
struct ScriptPictureEvent { int kind, picture, x, y; bool world; };
struct ScriptNoticeEvent { std::string name, label, detail; std::optional<int> amount; };
struct ExtendedDialogueEvent { std::string text, name; int head, place, showHead, color, frame; };
struct EndingEvent { std::string text; };
struct SceneImage
{
    int scene = -1, x = 0, y = 0, cameraX = 0, cameraY = 0;
    int face = 0, step = 0, picture = 0, event = -1;
    int16_t tiles[6][64][64]{};
    int16_t objects[200][11]{};
};
enum class SceneAnimationKind { Camera, Walk, Pictures };
struct SceneSpriteAnimation { int event, begin, end; bool fullRange = false; };
struct SceneAnimationEvent
{
    std::unique_ptr<const SceneImage> scene;
    SceneAnimationKind kind;
    int fromX = 0, fromY = 0, toX = 0, toY = 0;
    std::vector<SceneSpriteAnimation> sprites;
};
using PresentationEvent = std::variant<DialogueEvent, ScriptInstructionEvent, SceneRefreshEvent, SceneEnteredEvent, IntroductionEvent,
    BattleMovementEvent, BattleDeathsEvent, BattleProgressEvent, BattleStartedEvent, BattleFinishedEvent, RoleProgressEvent,
    ItemChangeEvent, ScreenFadeEvent, GameOverEvent, BattleCaptionEvent, BattleActionAnimationEvent,
    BattleEffectEvent, BattleNumbersEvent, BattleActorReadyEvent, BattleCommandResolvedEvent, PartySkillEffectEvent, MusicEvent,
    SoundEvent, DelayEvent, PaletteWriteEvent, ScriptTextEvent, ScriptRectangleEvent, ScriptPictureEvent, ScriptNoticeEvent,
    ExtendedDialogueEvent, EndingEvent, SceneAnimationEvent>;

} // namespace kysppc
