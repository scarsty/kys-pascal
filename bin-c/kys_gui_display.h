#pragma once
#include "kys_presentation_events.h"
#include <algorithm>
#include <functional>
#include <vector>

namespace kysppc
{
// The session retains paint functions for its visible, scoped interfaces. Their
// values come from the active menu/dialogue models, never from previous pixels.
struct GuiDisplayState
{
    struct Layer
    {
        size_t id;
        std::function<void()> paint;
    };
    std::vector<Layer> layers;
    std::function<void()> background;
    using ScriptOverlay = std::variant<ScriptTextEvent, ScriptRectangleEvent, ScriptPictureEvent>;
    std::vector<ScriptOverlay> script;
    size_t nextId = 0;
    bool painting = false;
    bool frameRequested = true;
};
class GuiLayer
{
    GuiDisplayState& state;
    size_t id;

public:
    GuiLayer(GuiDisplayState& state, std::function<void()> paint) : state(state), id(++state.nextId)
    { state.layers.push_back({ id, std::move(paint) }); state.frameRequested = true; }
    void hide()
    {
        state.frameRequested = true;
        std::erase_if(state.layers, [this](const auto& layer)
            {
                return layer.id == id;
            });
    }
    void show(std::function<void()> paint)
    {
        hide();
        state.layers.push_back({ id, std::move(paint) });
    }
    ~GuiLayer() { hide(); }
    GuiLayer(const GuiLayer&) = delete;
    GuiLayer& operator=(const GuiLayer&) = delete;
};
class GuiBackground
{
    GuiDisplayState& state;
    std::function<void()> previous;

public:
    GuiBackground(GuiDisplayState& state, std::function<void()> paint) : state(state), previous(std::move(state.background)) { state.background = std::move(paint); state.frameRequested = true; }
    ~GuiBackground() { state.background = std::move(previous); state.frameRequested = true; }
    GuiBackground(const GuiBackground&) = delete;
};

}    //namespace kysppc
