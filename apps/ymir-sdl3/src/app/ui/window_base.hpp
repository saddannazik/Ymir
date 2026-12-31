#pragma once

#include <app/shared_context.hpp>

#include <imgui.h>

#include <string>

namespace app::ui {

class WindowBase {
public:
    WindowBase(SharedContext &context);
    virtual ~WindowBase() = default;

    void Display();

    void RequestFocus();

    bool Open = false;

protected:
    SharedContext &m_context;

    struct WindowConfig {
        std::string name;
        ImGuiWindowFlags flags = ImGuiWindowFlags_None;
        bool allowClosingWithGamepad = true;
        // Visionmir: the window stays centered below the menu bar and can't be dragged around (it can still be
        // resized; it grows from the center)
        bool fixedCentered = false;
    };

    WindowConfig m_windowConfig;

    // Invoked before ImGui::Begin(...).
    // Can be used to set up window constraints, update name and flags dynamically, etc.
    virtual void PrepareWindow() {}

    // Draws the window's contents.
    virtual void DrawContents() = 0;

    // Visionmir: a size no bigger than the area below the menu bar (with a small margin), so that the window's title
    // bar and its close button always stay in view
    static ImVec2 FitWorkArea(ImVec2 size);

private:
    bool m_focusRequested = false;
};

} // namespace app::ui
