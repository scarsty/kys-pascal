#pragma once
#include "kys_state.h"
#include "kys_game.h"
#include "kys_script.h"
#include "kys_view.h"
#include "kys_presentation_events.h"
#include <memory>
namespace kysppc
{
class Campaign;
struct GameContent;
// Applied by Game at the operation boundary; producing a transfer costs no work.
struct ExplorationTransfer
{
    std::optional<int> location, event;
    std::optional<ScriptInvocation> script;
    std::optional<UseItemAction> item;
};
struct ExplorationExecution : GameView
{
    std::vector<PresentationEvent>& presentationEvents;
    ExplorationTransfer transfer;
    ExplorationExecution(GameView view, std::vector<PresentationEvent>& events)
        : GameView(view), presentationEvents(events) {}
};
struct ExplorationData
{
    int16_t inShip = 0;
    int16_t savedSceneIndex = 0;
    int16_t worldX = 0;
    int16_t worldY = 0;
    int16_t sceneX = 0;
    int16_t sceneY = 0;
    int16_t worldFacing = 0;
    int16_t shipX = 0;
    int16_t shipY = 0;
    int16_t shipX1 = 0;
    int16_t shipY1 = 0;
    int16_t shipFace = 0;
    int exitSceneMusicNum = 0;
    int sceneRolePic = 0;
    int needRefreshScene = 1;
    int cameraX = 0;
    int cameraY = 0;
    int sceneFacing = 0;
    int sceneStep = 0;
    int currentScene = 0;
    int sceneJumpGuardX = -1;
    int sceneJumpGuardY = -1;
    std::optional<SceneEntryContinuation> sceneEntry;
    short entrance[480][480]{};
};
class Exploration
{
public:
    explicit Exploration(const GameContent& content, Campaign& campaign);
    ~Exploration();
    const ExplorationData& view() const { return *data_; }
    const auto& entrances() const { return data_->entrance; }
    void rebuildEntrances();
    bool resolveTransition(ExplorationExecution& game);
    void beginEntry(ExplorationExecution& game, bool opening = false);
    bool advanceEntry(ExplorationExecution& game, bool scriptsActive);
    ActionResult face(ExplorationExecution& game, int direction);
    StepResult step(ExplorationExecution& game, int direction, StepMode mode = StepMode::Keyboard);
    InteractionReport interact(ExplorationExecution& game, int item = -1);
    ActionResult teleport(ExplorationExecution& game, const TeleportAction& action);
    NavigationResult navigate(ExplorationExecution& game, int x, int y);
    NavigationResult travel(ExplorationExecution& game, int scene);
    StepReport steps(ExplorationExecution& game, int direction, int count);
    InteractionReport approachEvent(ExplorationExecution& game, int slot, int item);
    void setScenePosition(int x, int y);
    void setWorldPosition(int x, int y);
    void setCamera(int x, int y);
    void setFacing(int facing);
    void setPicture(int picture);
    void setRefresh(int refresh);
    void setScene(int scene);
    void setExitMusic(int music);
    void resetStep();
    void resetEntry();
    void resetJumpGuard();
    void prepareScript();
private:
    const GameContent& content_;
    Campaign& campaign_;
    std::unique_ptr<ExplorationData> data_;
    bool beginEvent(ExplorationExecution& game, int event, int column, bool allowZero);
    bool checkEntrance(ExplorationExecution& game);
    NavigationResult navigateScene(ExplorationExecution& game, int x, int y);
    NavigationResult navigateWorld(ExplorationExecution& game, int x, int y, int destinationScene = -1);
    void restore(const GameState& snapshot);
    friend struct GameRuntime;
    friend struct GameFixtureAccess;
};
} // namespace kysppc
