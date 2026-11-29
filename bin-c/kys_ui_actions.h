#pragma once
#include <SDL3/SDL_events.h>
#include <SDL3/SDL_keycode.h>
#include <SDL3/SDL_mouse.h>

namespace kysppc
{
enum class UiActionKind
{
    None, Navigate, StopMoving, PageSelection, Confirm, Cancel, Interact,
    ToggleSelection, Reroll, Point, PointerMove, Key, Text, Backspace, FocusLost
};
enum class UiNavigation { Press, Release, Movement };
enum class UiActionSource { Keyboard, Pointer, System };

// Bindings express the few differences between controls. Hit testing and game
// rules remain with the screen consuming the action.
struct UiBindings
{
    UiNavigation navigation = UiNavigation::Press;
    UiActionKind enter = UiActionKind::Confirm;
    UiActionKind space = UiActionKind::Confirm;
    UiActionKind primary = UiActionKind::Confirm;
    UiActionKind secondary = UiActionKind::Cancel;
    UiActionKind middle = UiActionKind::None;
    bool leftCancels = false;
};
struct UiAction
{
    UiActionKind kind = UiActionKind::None;
    UiActionSource source = UiActionSource::System;
    int dx = 0, dy = 0;
    float x = 0, y = 0; // Logical UI coordinates, also for pointer activation.
    bool repeat = false;
    SDL_Keycode key = 0; // Only raw-key/script and specialized entry controls need this.
    bool fromPointer() const { return source == UiActionSource::Pointer; }
};

// Pure translation, after joystick/keypad normalization by GuiInput. Keeping it
// independent of the renderer makes the input contract testable without a window.
inline UiAction translateUiAction(const SDL_Event& event, UiBindings bindings = {},
    float scaleX = 1, float scaleY = 1)
{
    UiAction action;
    if (event.type == SDL_EVENT_KEY_DOWN || event.type == SDL_EVENT_KEY_UP)
    {
        action.source = UiActionSource::Keyboard;
        action.key = event.key.key;
        action.repeat = event.key.repeat;
        const bool released = event.type == SDL_EVENT_KEY_UP;
        switch (event.key.key)
        {
        case SDLK_LEFT: action.dx = -1; break;
        case SDLK_RIGHT: action.dx = 1; break;
        case SDLK_UP: action.dy = -1; break;
        case SDLK_DOWN: action.dy = 1; break;
        }
        if (action.dx || action.dy)
        {
            if (released && bindings.leftCancels && action.dx < 0) action.kind = UiActionKind::Cancel;
            else if (released && bindings.navigation == UiNavigation::Movement) action.kind = UiActionKind::StopMoving;
            else if (released == (bindings.navigation == UiNavigation::Release)) action.kind = UiActionKind::Navigate;
            return action;
        }
        if (!released)
        {
            if (event.key.key == SDLK_PAGEUP || event.key.key == SDLK_PAGEDOWN)
            {
                action.kind = UiActionKind::PageSelection;
                action.dy = event.key.key == SDLK_PAGEUP ? -1 : 1;
            }
            return action;
        }
        switch (event.key.key)
        {
        case SDLK_RETURN: case SDLK_KP_ENTER: action.kind = bindings.enter; break;
        case SDLK_SPACE: action.kind = bindings.space; break;
        case SDLK_ESCAPE: action.kind = UiActionKind::Cancel; break;
        case SDLK_BACKSPACE: action.kind = UiActionKind::Backspace; break;
        default: action.kind = UiActionKind::Key; break;
        }
    }
    else if (event.type == SDL_EVENT_MOUSE_MOTION || event.type == SDL_EVENT_MOUSE_BUTTON_UP)
    {
        action.source = UiActionSource::Pointer;
        if (event.type == SDL_EVENT_MOUSE_MOTION)
        {
            action.kind = UiActionKind::PointerMove;
            action.x = event.motion.x * scaleX;
            action.y = event.motion.y * scaleY;
        }
        else
        {
            action.x = event.button.x * scaleX;
            action.y = event.button.y * scaleY;
            switch (event.button.button)
            {
            case SDL_BUTTON_LEFT: action.kind = bindings.primary; break;
            case SDL_BUTTON_RIGHT: action.kind = bindings.secondary; break;
            case SDL_BUTTON_MIDDLE: action.kind = bindings.middle; break;
            }
        }
    }
    else if (event.type == SDL_EVENT_TEXT_INPUT) action.kind = UiActionKind::Text;
    else if (event.type == SDL_EVENT_WINDOW_FOCUS_LOST) action.kind = UiActionKind::FocusLost;
    return action;
}
}
