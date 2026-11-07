#pragma once
#include "kys_gui_input.h"
#include "kys_content.h"
#include "kys_battle_gui.h"
#include <functional>
namespace kysppc
{
struct GuiSessionCallbacks
{
    std::function<void()> driveGuiGameOperation, driveGuiGameStep, playGuiGameEvents, resetPresentation;
    std::function<void(bool)> playScreenFade;
    std::function<void(int)> showSceneName;
    std::function<int()> walkInScene;
    std::function<ActionResult(int)> useGuiItem;
    std::function<ActionResult(PartySkill)> useGuiPartySkill;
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
    int commonMenu(int x, int y, int w, std::span<const std::string> menuString, int default_ = 0, std::function<void(int)> fn = {});
    int commonMenu2(int x, int y, int w, std::span<const std::string, 2> menuString);
    int commonScrollMenu(int x, int y, int w, int maxshow, std::span<const std::string> menuString);
    int commonGridMenu(int x, int y, int cols, int cellW, int maxShowRows, std::span<const std::string> menuString, std::span<const bool> disabled = {});
    int selectOneTeamMember(int x, int y, const std::string& str, int list1, int list2, int list3 = -1);
    void menuEsc();
    void showMenu(int menu);
    int selectGuiItem();
    void menuSettings();
    void menuStatus();
    void showStatus(int rnum);
    void showStatus(int rnum, int x, int y);
    void showStatus(int rnum, const TRole& role, int x, int y);
    void showSimpleStatus(int rnum, int x, int y);
    void showSimpleStatus(const TRole& role, int x, int y);
    int menuSystem();
    void showSaveFailure(const ActionResult& outcome);
    void menuLoad();
    int menuLoadAtBeginning();
    void menuSave();
    void menuQuit();
    int teleport();
    int teleportByList();
    void showIntroduction(const std::string& text);
    bool enterString(std::string& str, int x, int y, int w, int h);
    int selectTeamMembers();
    BattleCommand selectGuiBattleCommand(int actor);
    GuiBattleAimResult selectGuiBattleAim(const GuiBattleAim& request);
    int waitAnyKey();
    void setModVersion();
    void readFiles();
    void quitConfirm();
private:
    void drawItemFrame(int x, int y);
    void menuLeave();
    std::string settingsIniPath();
    void saveToggleOptionToIni(const char* section, const char* key, int value);
    void saveOptionToIni(const char* section, const char* key, const std::string& value);
    void saveSystemToggleSettings();
    std::string growthSettingLabel();
    void menuGrowthSettings(const SDL_Rect& parent, const std::function<void()>& onChange);
    void showStatusByTeam(int tnum);
    int battleMenu(int bnum);
    int selectMagic(int rnum);
    bool teamModeMenu(std::vector<BattleAutoMode>& choices);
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
