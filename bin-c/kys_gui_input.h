#pragma once
#include "kys_gui_renderer.h"
#include "kys_gui_preferences.h"
#include "kys_dialogue_input.h"
#include <functional>
namespace kysppc
{
class GuiInput
{
public:
    GuiInput(GuiRenderer& renderer, GuiPreferences& settings, AudioPlayer& player)
        : render(renderer), preferences(settings), audio(player) {}
    ~GuiInput();
    GuiInput(const GuiInput&) = delete;
    GuiInput& operator=(const GuiInput&) = delete;
    void watchEvents();
    void setQuitHandler(std::function<void()> handler) { quitHandler = std::move(handler); }
    const SDL_Event& event() const { return event_; }
    bool push() { return SDL_PushEvent(&event_); }
    bool poll() { return SDL_PollEvent(&event_); }
    bool wait() { return SDL_WaitEvent(&event_); }
    void setEventType(uint32_t type) { event_.type = type; }
    void setKey(SDL_Keycode key) { event_.key.key = key; }
    void setButton(uint8_t button) { event_.button.button = button; }
    void setBattleSelecting(bool value) { battleSelecting = value; }
    void clearAutoEscape() { battleAutoEscapePressed = false; }
    bool autoEscape() const { return battleAutoEscapePressed; }
    bool dialogueHeld(bool held, uint32_t now) { return dialogueAdvance.held(held, now); }
    bool dialogueRelease(bool confirm) { return dialogueAdvance.release(confirm); }
    void resetDialogue() { dialogueAdvance.reset(); }
    uint32_t checkBasicEvent();
    void getMouseState(int& x, int& y);
    int angleToDirection(double y, double x);
    void cleanKeyValue();
    bool inReturn(int x, int y);
    bool inEscape(int x, int y);
    uint32_t inVirtualKey(int x, int y, uint32_t& value);
    void getMousePosition(int& x, int& y, int x0, int y0, int yp = 0);
    void getMapPositionFromScreen(int& x, int& y, float px, float py, int x0, int y0, int yp = 0);
    bool mouseInRegion(int x, int y, int w, int h);
    bool mouseInRegion(int x, int y, int w, int h, int& x1, int& y1);
private:
    static bool eventFilter(void* context, SDL_Event* event);
    bool filter(SDL_Event* event);
    GuiRenderer& render;
    GuiPreferences& preferences;
    AudioPlayer& audio;
    std::function<void()> quitHandler;
    bool watching = false;
    int destinationEvent = -1;
    DialogueAdvanceState dialogueAdvance;
    SDL_Event event_ = { };
    bool battleAutoEscapePressed = false;    // 自动战斗中ESC被按下的标志（防止事件被后续事件覆盖）
    uint32 joyReturn = 0, joyEscape = 0;
    uint32 joyLeft = 0, joyRight = 0, joyUp = 0, joyDown = 0;
    uint32 joyMouseLeft = 0, joyAxisDelay = 0;
    int fingerCount = 0;      // 双指操作计数
    uint32 fingerTick = 0;    // 双指操作间隔
    bool freeWalking = false;
    bool battleSelecting = false;    // 是否处于战场上选择
    uint32 virtualKeyValue = 0;
};
}
