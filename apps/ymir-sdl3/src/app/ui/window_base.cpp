#include "window_base.hpp"

#include <algorithm>

namespace app::ui {

WindowBase::WindowBase(SharedContext &context)
    : m_context(context) {}

void WindowBase::Display() {
    if (!Open) {
        return;
    }

    PrepareWindow();
    if (!Open) {
        // Second opportunity to close the window
        return;
    }

    if (m_focusRequested) {
        m_focusRequested = false;
        ImGui::SetNextWindowFocus();
    }

    ImGuiWindowFlags flags = m_windowConfig.flags;
    if (m_windowConfig.fixedCentered) {
        const ImGuiViewport *vp = ImGui::GetMainViewport();
        ImGui::SetNextWindowPos(ImVec2(vp->WorkPos.x + vp->WorkSize.x * 0.5f, vp->WorkPos.y + vp->WorkSize.y * 0.5f),
                                ImGuiCond_Always, ImVec2(0.5f, 0.5f));
        flags |= ImGuiWindowFlags_NoMove | ImGuiWindowFlags_NoCollapse;
    }

    if (ImGui::Begin(m_windowConfig.name.c_str(), &Open, flags)) {
        // Visionmir: a centered window taller or wider than the area below the menu bar would hide its title bar
        // (and the close button): shrink it to fit (it scrolls)
        if (m_windowConfig.fixedCentered && !(flags & ImGuiWindowFlags_AlwaysAutoResize)) {
            const ImVec2 size = ImGui::GetWindowSize();
            const ImVec2 fit = FitWorkArea(size);
            if (fit.x < size.x || fit.y < size.y) {
                ImGui::SetWindowSize(fit);
            }
        }

        DrawContents();

        // Visionmir: Esc closes a centered window (when it has the focus and nothing is being typed)
        if (m_windowConfig.fixedCentered && ImGui::IsWindowFocused(ImGuiFocusedFlags_RootAndChildWindows) &&
            !ImGui::GetIO().WantTextInput && !ImGui::IsPopupOpen("", ImGuiPopupFlags_AnyPopupId) &&
            ImGui::IsKeyPressed(ImGuiKey_Escape, false)) {
            Open = false;
        }

        // Close the window if nothing is focused and B/Circle is pressed

        if (m_windowConfig.allowClosingWithGamepad && ImGui::IsWindowFocused() && !ImGui::IsAnyItemFocused() &&
            !ImGui::GetIO().NavVisible && ImGui::IsKeyPressed(ImGuiKey_GamepadFaceRight)) {
            Open = false;
        }
    }
    ImGui::End();
}

ImVec2 WindowBase::FitWorkArea(ImVec2 size) {
    const ImGuiViewport *vp = ImGui::GetMainViewport();
    const float margin = 8.0f;
    return ImVec2(std::max(1.0f, std::min(size.x, vp->WorkSize.x - margin * 2.0f)),
                  std::max(1.0f, std::min(size.y, vp->WorkSize.y - margin * 2.0f)));
}

void WindowBase::RequestFocus() {
    if (Open) {
        m_focusRequested = true;
    }
}

} // namespace app::ui
