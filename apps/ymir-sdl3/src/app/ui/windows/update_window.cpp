#include "update_window.hpp"

#include <app/i18n.hpp>
#include <app/imgui_data.hpp>
#include <app/services/graphics_service.hpp>
#include <app/ui/theme.hpp>
#include <app/update_checker.hpp>
#include <app/visionmir_version.hpp>

#include <SDL3/SDL_misc.h>

#include <fmt/format.h>

#include <string>

namespace app::ui {

UpdateWindow::UpdateWindow(SharedContext &context)
    : WindowBase(context) {

    m_windowConfig.name = "Atualização disponível";
    m_windowConfig.flags = ImGuiWindowFlags_AlwaysAutoResize | ImGuiWindowFlags_NoCollapse;
    m_windowConfig.fixedCentered = true; // Visionmir: fixed in the center
}

void UpdateWindow::PrepareWindow() {
    // Close window if no updates are actually available
    {
        std::unique_lock lock{m_context.locks.targetUpdate};
        if (!m_context.targetUpdate) {
            Open = false;
            return;
        }
    }
    m_windowConfig.name = fmt::format("{}###update_window", TR("Atualização disponível"));

    auto *vp = ImGui::GetMainViewport();
    ImGui::SetNextWindowPos(ImVec2(vp->Pos.x + vp->Size.x * 0.5f, vp->Pos.y + vp->Size.y * 0.5f), ImGuiCond_Appearing,
                            ImVec2(0.5f, 0.5f));
}

void UpdateWindow::DrawContents() {
    // Visionmir: "Nova versão do Visionmir" with the icon, versions and Baixar / Ver novidades / Fechar
    std::string newVersion;
    std::string downloadURL;
    std::string notesURL;
    {
        std::unique_lock lock{m_context.locks.targetUpdate};
        if (m_context.targetUpdate) {
            const auto &info = m_context.targetUpdate->info;
            newVersion = VisionmirVersionText(info.version);
            downloadURL = info.downloadURL;
            notesURL = info.releaseNotesURL;
        }
    }

    const YmirImGuiData *imguiData = GetYmirImGuiData();
    const float scale = imguiData->displayScale;
    const float fontSize = ImGui::GetFontSize();
    const auto &palette = theme::Current();
    const auto &graphicsService = m_context.serviceLocator.GetRequired<services::GraphicsService>();

    // ---- Header ----
    const float iconSize = 64.0f * scale;
    ImGui::Image(graphicsService.GetImGuiTextureID(m_context.images.ymirLogo.texture), ImVec2(iconSize, iconSize));
    ImGui::SameLine(0.0f, fontSize * 0.8f);
    ImGui::BeginGroup();
    ImGui::Dummy(ImVec2(0.0f, (iconSize - fontSize * 2.6f) * 0.5f));
    ImGui::PushFont(imguiData->fonts.sansSerif.bold, imguiData->fontSizes.large);
    ImGui::TextUnformatted(TR("Nova versão do Visionmir"));
    ImGui::PopFont();
    ImGui::TextDisabled("%s", TR("Saiu uma versão nova no GitHub."));
    ImGui::EndGroup();
    ImGui::Spacing();

    // ---- Versions ----
    const float boxW = fontSize * 22.0f;
    ImGui::PushStyleColor(ImGuiCol_ChildBg, palette.light ? IM_COL32_WHITE : palette.panel);
    ImGui::PushStyleVar(ImGuiStyleVar_ChildRounding, fontSize * 0.3f);
    ImGui::BeginChild("##versions", ImVec2(boxW, 0.0f),
                      ImGuiChildFlags_Borders | ImGuiChildFlags_AutoResizeY | ImGuiChildFlags_AlwaysUseWindowPadding);
    const float col = fontSize * 8.0f;
    ImGui::TextDisabled("%s", TR("Sua versão"));
    ImGui::SameLine(col);
    ImGui::TextUnformatted(Visionmir_VERSION);
    ImGui::TextDisabled("%s", TR("Nova versão"));
    ImGui::SameLine(col);
    ImGui::PushStyleColor(ImGuiCol_Text, palette.accent);
    ImGui::PushFont(imguiData->fonts.sansSerif.bold, 0.0f);
    ImGui::TextUnformatted(newVersion.empty() ? "..." : newVersion.c_str());
    ImGui::PopFont();
    ImGui::PopStyleColor();
    ImGui::EndChild();
    ImGui::PopStyleVar();
    ImGui::PopStyleColor();
    ImGui::Spacing();

    // ---- Buttons (right-aligned) ----
    const ImGuiStyle &style = ImGui::GetStyle();
    const char *closeLabel = TR("Fechar");
    const char *notesLabel = TR("Ver novidades");
    const char *downloadLabel = TR("Baixar");
    const float buttonsW = ImGui::CalcTextSize(closeLabel).x + ImGui::CalcTextSize(notesLabel).x +
                           ImGui::CalcTextSize(downloadLabel).x + style.FramePadding.x * 6.0f +
                           style.ItemSpacing.x * 2.0f;
    ImGui::SetCursorPosX(ImGui::GetCursorPosX() + std::max(0.0f, boxW - buttonsW));
    if (ImGui::Button(closeLabel)) {
        Open = false;
    }
    ImGui::SameLine();
    ImGui::BeginDisabled(notesURL.empty());
    if (ImGui::Button(notesLabel)) {
        SDL_OpenURL(notesURL.c_str());
    }
    ImGui::EndDisabled();
    ImGui::SameLine();
    ImGui::BeginDisabled(downloadURL.empty());
    ImGui::PushStyleColor(ImGuiCol_Button, palette.accent);
    ImGui::PushStyleColor(ImGuiCol_ButtonHovered, palette.accentBright);
    ImGui::PushStyleColor(ImGuiCol_ButtonActive, palette.accent);
    ImGui::PushStyleColor(ImGuiCol_Text, IM_COL32_WHITE);
    if (ImGui::Button(downloadLabel)) {
        SDL_OpenURL(downloadURL.c_str());
        Open = false;
    }
    ImGui::PopStyleColor(4);
    ImGui::EndDisabled();
}

} // namespace app::ui
