#include "update_onboarding_window.hpp"

#include <app/settings.hpp>

#include <app/ui/widgets/common_widgets.hpp>

#include <app/events/gui_event_factory.hpp>

#include <app/imgui_data.hpp>

#include <util/os_features.hpp>

#include <app/i18n.hpp>
#include <app/ui/theme.hpp>

#include <fmt/format.h>

#include <fstream>

namespace app::ui {

UpdateOnboardingWindow::UpdateOnboardingWindow(SharedContext &context)
    : WindowBase(context) {

    m_windowConfig.name = "Procurar atualizações";
    m_windowConfig.flags = ImGuiWindowFlags_AlwaysAutoResize | ImGuiWindowFlags_NoCollapse;
    m_windowConfig.fixedCentered = true; // Visionmir: fixed in the center
    m_checkForUpdates = true;
}

void UpdateOnboardingWindow::PrepareWindow() {
    m_windowConfig.name = fmt::format("{}###update_onboarding_window", TR("Procurar atualizações"));
    auto *vp = ImGui::GetMainViewport();
    ImGui::SetNextWindowPos(ImVec2(vp->Pos.x + vp->Size.x * 0.5f, vp->Pos.y + vp->Size.y * 0.5f), ImGuiCond_Appearing,
                            ImVec2(0.5f, 0.5f));
}

void UpdateOnboardingWindow::DrawContents() {
    const YmirImGuiData *imguiData = GetYmirImGuiData();
    const float wrapW = 420.0f * imguiData->displayScale;
    ImGui::PushTextWrapPos(wrapW);

    ImGui::TextUnformatted(TR("O Visionmir pode verificar, ao abrir, se saiu uma versão nova."));
    ImGui::TextDisabled("%s", TR("Precisa de internet e acessa só a página do Visionmir no github.com."));
    ImGui::Spacing();
    ImGui::Checkbox(TR("Procurar atualizações ao abrir"), &m_checkForUpdates);
    ImGui::TextDisabled("%s", TR("Dá para mudar depois em Configurações → Geral."));
    ImGui::Spacing();

    const auto &palette = theme::Current();
    const ImGuiStyle &style = ImGui::GetStyle();
    const char *laterLabel = TR("Decidir depois");
    const char *okLabel = TR("Confirmar");
    const float buttonsW = ImGui::CalcTextSize(laterLabel).x + ImGui::CalcTextSize(okLabel).x +
                           style.FramePadding.x * 4.0f + style.ItemSpacing.x;
    ImGui::SetCursorPosX(ImGui::GetCursorPosX() + std::max(0.0f, wrapW - buttonsW - style.WindowPadding.x));
    if (ImGui::Button(laterLabel)) {
        Open = false;
    }
    ImGui::SameLine();
    ImGui::PushStyleColor(ImGuiCol_Button, palette.accent);
    ImGui::PushStyleColor(ImGuiCol_ButtonHovered, palette.accentBright);
    ImGui::PushStyleColor(ImGuiCol_ButtonActive, palette.accent);
    ImGui::PushStyleColor(ImGuiCol_Text, IM_COL32_WHITE);
    const bool confirm = ImGui::Button(okLabel);
    ImGui::PopStyleColor(4);
    if (confirm) {
        const auto updatesPath = m_context.profile.GetPath(ProfilePath::PersistentState) / "updates";
        const auto onboardedPath = updatesPath / ".onboarded-visionmir";
        std::error_code ec{};
        std::filesystem::create_directories(updatesPath, ec);
        std::ofstream{onboardedPath};

        util::os::SetFileHidden(onboardedPath, true);

        auto &settings = m_context.serviceLocator.GetRequired<Settings>();
        settings.general.checkForUpdates = m_checkForUpdates;
        settings.general.includeRollingBuilds = false;
        settings.MakeDirty();
        if (m_checkForUpdates) {
            m_context.EnqueueEvent(events::gui::CheckForUpdates());
        }
        Open = false;
    }

    ImGui::PopTextWrapPos();
}

} // namespace app::ui
