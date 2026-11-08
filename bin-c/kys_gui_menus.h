#pragma once
#include "kys_gui_input.h"
#include "kys_content.h"
#include "kys_battle_gui.h"
#include <functional>
namespace kysppc
{
struct GuiSessionCallbacks
{
    std::function<void()> resetPresentation;
    std::function<UiTask<void>()> driveGuiGameOperation, driveGuiGameStep, playGuiGameEvents;
    std::function<UiTask<void>(bool)> playScreenFade;
    std::function<UiTask<void>(int)> showSceneName;
    std::function<UiTask<int>()> walkInScene;
    std::function<UiTask<ActionResult>(int)> useGuiItem;
    std::function<UiTask<ActionResult>(PartySkill)> useGuiPartySkill;
};
// Menus retain frontend collaborators; callbacks coordinate Game/presentation transfers.
class GuiMenus
{
public:
    GuiMenus(Game& game, GuiRenderer& renderer, GuiInput& events, GuiPreferences& settings,
        AudioPlayer& player, const GuiSessionCallbacks& callbacks)
        : view(game.view()), owner(game), render(renderer), input(events), preferences(settings), audio(player), session(callbacks) {}
    GuiMenus(const GuiMenus&) = delete;
    GuiMenus& operator=(const GuiMenus&) = delete;
    UiTask<int> commonMenu(int x, int y, int w, std::span<const std::string> menuString, int default_ = 0, std::function<void(int)> fn = {});
    UiTask<int> menu(int x, int y, int w, std::vector<std::string> options, int default_ = 0, std::function<void(int)> fn = {});
    UiTask<int> commonMenu2(int x, int y, int w, std::span<const std::string, 2> menuString);
    UiTask<int> commonScrollMenu(int x, int y, int w, int maxshow, std::span<const std::string> menuString);
    UiTask<int> commonGridMenu(int x, int y, int cols, int cellW, int maxShowRows, std::span<const std::string> menuString, std::span<const bool> disabled = {});
    UiTask<int> selectOneTeamMember(int x, int y, const std::string& str, int list1, int list2, int list3 = -1);
    UiTask<void> menuEsc();
    void showMenu(int menu);
    UiTask<int> selectGuiItem();
    UiTask<void> menuSettings();
    UiTask<void> menuStatus();
    void showStatus(int rnum);
    void showStatus(int rnum, int x, int y);
    void showStatus(int rnum, const TRole& role, int x, int y);
    void showSimpleStatus(int rnum, int x, int y);
    void showSimpleStatus(const TRole& role, int x, int y);
    UiTask<int> menuSystem();
    UiTask<void> showSaveFailure(const ActionResult& outcome);
    UiTask<void> menuLoad();
    UiTask<int> menuLoadAtBeginning();
    UiTask<void> menuSave();
    UiTask<void> menuQuit();
    UiTask<int> teleport();
    UiTask<int> teleportByList();
    UiTask<bool> enterString(std::string& str, int x, int y, int w, int h);
    UiTask<int> selectTeamMembers();
    UiTask<BattleCommand> selectGuiBattleCommand(int actor);
    UiTask<GuiBattleAimResult> selectGuiBattleAim(const GuiBattleAim& request);
    UiTask<int> waitAnyKey();
    UiTask<int> key();
    void setModVersion();
    void readFiles();
    UiTask<void> quitConfirm();
private:
    void drawItemFrame(int x, int y);
    UiTask<void> menuLeave();
    std::string settingsIniPath();
    void saveToggleOptionToIni(const char* section, const char* key, int value);
    void saveOptionToIni(const char* section, const char* key, const std::string& value);
    void saveSystemToggleSettings();
    std::string growthSettingLabel();
    UiTask<void> menuGrowthSettings(const SDL_Rect& parent);
    void showStatusByTeam(int tnum);
    UiTask<int> battleMenu(int bnum);
    UiTask<int> selectMagic(int rnum);
    UiTask<bool> teamModeMenu(std::vector<BattleAutoMode>& choices);
    GameView view;
    Game& owner;
    GuiRenderer& render;
    GuiInput& input;
    GuiPreferences& preferences;
    AudioPlayer& audio;
    const GuiSessionCallbacks& session;
    bool sortInventoryById = false;
    bool askingQuit = false;
};
}
