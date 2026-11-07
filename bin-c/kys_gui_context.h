#pragma once
#include "kys_backend.h"
#include "kys_gui_exploration.h"
namespace kysppc
{
struct GuiExit {};
class GuiSession
{
public:
    explicit GuiSession(Game& game);
    void run(bool phoneMode);
private:
    // Construction order keeps borrowed collaborators alive until their users die.
    GameView view;
    Game& owner;
    GuiPreferences preferences;
    AudioPlayer audio;
    GuiAnimationState animation;
    GuiDisplayState display;
    GuiRenderer render{ view, display, animation, preferences, audio };
    GuiInput input{render, preferences, audio};
    GuiSessionCallbacks callbacks;
    GuiMenus menus{owner, render, input, preferences, audio, callbacks};
    GuiExplorationInput exploration{owner, render, input, menus, preferences, animation, audio, callbacks};
    int previousBattleMusic = -1;
    void resetPresentation()
    {
        display.script.clear();
        exploration.reset();
        render.invalidateMap();
    }
    void playSceneAnimation(const SceneAnimationEvent& animation);
    void playScriptNotice(const ScriptNoticeEvent& notice);
    int waitDialogueAdvance();
    void playDialogue(const std::string& talkstr, int headnum, int dismode);
    int enterNumber(int minValue, int maxValue, int x, int y, int initialValue = 0);
    void playEnding(const EndingEvent& ending);
    void playExtendedDialogue(const ExtendedDialogueEvent& dialogue);
    void playScreenFade(bool out);
    void selectModeColor(int mode, uint32_t& color1, uint32_t& color2, std::string& str);
    void playItemChange(const ItemChangeEvent& change);
    void playBattleStarted(const BattleStartedEvent& started);
    void playRoleProgress(const RoleProgressEvent& progress);
    void drawBattleSnapshot(const BattleSceneImage& scene, int actionActor = -1, int actionFrame = -1,
    const BattleEffectEvent* effect = nullptr, int effectFrame = 0, int minimumDelay = 0);
    void playBattleAction(const BattleActionAnimationEvent& action);
    void playBattleEffect(const BattleEffectEvent& effect);
    void playBattleNumbers(const BattleNumbersEvent& numbers);
    void drawBattleImages(const BattleSceneImage& scene, int cameraX, int cameraY,
    int movingActor = -1, int movingFace = 0, int fade = 0);
    void playBattleMovement(const BattleMovementEvent& movement);
    void driveGuiGameStep();
    bool answerGuiScriptInput();
    void playGuiGameEvents();
    void playGuiGameEvents(const std::vector<PresentationEvent>& events);
    void showGuiCommandRejection(const ActionResult& outcome);
    int chooseGuiPartyMember(const std::vector<PartyMemberChoice>& members, const std::string& title,
    int16_t TRole::*primary = nullptr, int16_t TRole::*secondary = nullptr, int16_t TRole::*tertiary = nullptr);
    bool confirmGuiItem(const std::string& title);
    ActionResult useGuiItem(int item);
    ActionResult useGuiPartySkill(PartySkill skill);
    bool startNewGame();
    void start();
    bool acceptStartingStats(bool fixed);
    void driveGuiGameOperation();
    friend struct GameFixtureAccess;
};
}
