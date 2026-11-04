#pragma once

#include "kys_continuation.h"
struct GameRuntime;
void PlaySceneAnimation(GameRuntime& game, const SceneAnimationEvent& animation);
void PlayExtendedDialogue(GameRuntime& game, const ExtendedDialogueEvent& dialogue);
void PlayScriptNotice(GameRuntime& game, const ScriptNoticeEvent& notice);
void PlayEnding(GameRuntime& game, const EndingEvent& ending);
