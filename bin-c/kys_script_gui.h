#pragma once

#include "kys_presentation_events.h"

namespace kysppc
{
struct GuiContext;
void playSceneAnimation(GuiContext& game, const SceneAnimationEvent& animation);
void playExtendedDialogue(GuiContext& game, const ExtendedDialogueEvent& dialogue);
void playScriptNotice(GuiContext& game, const ScriptNoticeEvent& notice);
void playEnding(GuiContext& game, const EndingEvent& ending);

void playDialogue(GuiContext& game, const std::string& text, int head, int mode);
int enterNumber(GuiContext& game, int minimum, int maximum, int x, int y, int initial = 0);

} // namespace kysppc
