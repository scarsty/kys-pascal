#pragma once

#include "kys_continuation.h"
struct GuiContext;
void PlaySceneAnimation(GuiContext& game, const SceneAnimationEvent& animation);
void PlayExtendedDialogue(GuiContext& game, const ExtendedDialogueEvent& dialogue);
void PlayScriptNotice(GuiContext& game, const ScriptNoticeEvent& notice);
void PlayEnding(GuiContext& game, const EndingEvent& ending);

void PlayDialogue(GuiContext& game, const std::string& text, int head, int mode);
int EnterNumber(GuiContext& game, int minimum, int maximum, int x, int y, int initial = 0);
