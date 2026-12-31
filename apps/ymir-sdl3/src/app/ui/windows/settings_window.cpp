#include "settings_window.hpp"

#include <algorithm>

#include <app/i18n.hpp>
#include <app/events/gui_event_factory.hpp>
#include <app/imgui_data.hpp>
#include <app/ui/fonts/IconsMaterialSymbols.h>

#include <array>

using namespace ymir;

namespace app::ui {

SettingsWindow::SettingsWindow(SharedContext &context)
    : WindowBase(context)
    , m_generalSettingsView(context)
    , m_profilesSettingsView(context)
    , m_guiSettingsView(context)
    , m_hotkeysSettingsView(context)
    , m_systemSettingsView(context)
    , m_iplSettingsView(context)
    , m_inputSettingsView(context)
    , m_videoSettingsView(context)
    , m_audioSettingsView(context)
    , m_cartSettingsView(context)
    , m_cdblockSettingsView(context)
    , m_tweaksSettingsView(context) {

    // The part after ### keeps the window ID, so the saved position and size still apply
    m_windowConfig.name = TR("Configurações###Settings");
    m_windowConfig.fixedCentered = true; // Visionmir: fixed in the center
}

void SettingsWindow::OpenTab(SettingsTab tab) {
    Open = true;
    m_selectedTab = tab;
    RequestFocus();
}

void SettingsWindow::PrepareWindow() {
    m_windowConfig.name = std::string{TR("Configurações")} + "###Settings";
    auto *vp = ImGui::GetMainViewport();
    // Visionmir: centered when it opens and again whenever the main window changes size (e.g. when the game library
    // appears and the main window grows to its minimum size); otherwise ImGui pushes it up or down to keep it inside
    static ImVec2 lastViewportSize{0, 0};
    const bool viewportChanged = vp->WorkSize.x != lastViewportSize.x || vp->WorkSize.y != lastViewportSize.y;
    lastViewportSize = vp->WorkSize;
    ImGui::SetNextWindowPos(ImVec2(vp->WorkPos.x + vp->WorkSize.x * 0.5f, vp->WorkPos.y + vp->WorkSize.y * 0.5f),
                            viewportChanged ? ImGuiCond_Always : ImGuiCond_Appearing, ImVec2(0.5f, 0.5f));

    const YmirImGuiData *imguiData = GetYmirImGuiData();
    // Room for the controller page (picture between two columns) next to the side menu, but never bigger than the
    // area below the menu bar
    const float margin = 8.0f * imguiData->displayScale;
    const ImVec2 maxSize(std::min(1600 * imguiData->displayScale, vp->WorkSize.x - margin * 2),
                         std::min(1000 * imguiData->displayScale, vp->WorkSize.y - margin * 2));
    const ImVec2 minSize(std::min(960 * imguiData->displayScale, maxSize.x),
                         std::min(560 * imguiData->displayScale, maxSize.y));
    ImGui::SetNextWindowSizeConstraints(minSize, maxSize);
}

bool SettingsWindow::IsFavorite(SettingsTab tab) const {
    const auto &favorites = m_context.serviceLocator.GetRequired<Settings>().gui.favoriteSettingsTabs;
    return std::find(favorites.begin(), favorites.end(), (int)tab) != favorites.end();
}

void SettingsWindow::DrawContents() {
    // Visionmir: categories in a side menu, in the style of Eden, instead of a row of tabs
    using Category = SettingsCategory;
    const auto &kCategories = kSettingsCategories;

    // A tab requested through OpenTab() becomes the current one
    if (m_selectedTab != SettingsTab::None) {
        m_currentTab = m_selectedTab;
        m_selectedTab = SettingsTab::None;
    }

    m_windowConfig.allowClosingWithGamepad = true;

    const YmirImGuiData *imguiData = GetYmirImGuiData();
    const float fontSize = ImGui::GetFontSize();
    const float sidebarWidth = fontSize * 11.5f;

    // Side menu
    if (ImGui::BeginChild("##settings_categories", ImVec2(sidebarWidth, 0), ImGuiChildFlags_Borders)) {
        ImGui::PushStyleVar(ImGuiStyleVar_SelectableTextAlign, ImVec2(0.0f, 0.5f));
        for (const Category &category : kCategories) {
            std::string label = std::string{category.icon} + "  " + TR(category.label);
            if (IsFavorite(category.tab)) {
                label += "  " ICON_MS_STAR; // favorite page (shown in the library footer)
            }
            if (ImGui::Selectable(label.c_str(), m_currentTab == category.tab, ImGuiSelectableFlags_None,
                                  ImVec2(0, fontSize * 2.0f))) {
                m_currentTab = category.tab;
                // Visionmir: Controles opens its own window right away, like Eden
                if (category.tab == SettingsTab::Input) {
                    m_context.EnqueueEvent(events::gui::OpenPeripheralBindsEditor(0, 0));
                }
            }
        }
        ImGui::PopStyleVar();
    }
    ImGui::EndChild();

    ImGui::SameLine();

    // Contents of the selected category
    if (ImGui::BeginChild("##settings_contents", ImVec2(0, 0), ImGuiChildFlags_None)) {
        for (const Category &category : kCategories) {
            if (category.tab == m_currentTab) {
                ImGui::PushFont(imguiData->fonts.sansSerif.bold, imguiData->fontSizes.xlarge);
                ImGui::AlignTextToFramePadding();
                ImGui::TextUnformatted(TR(category.label));
                // Visionmir: star to make the page a favorite (up to 3; they show as icons in the library footer)
                ImGui::SameLine();
                {
                    auto &favorites = m_context.serviceLocator.GetRequired<Settings>().gui.favoriteSettingsTabs;
                    const bool favorite = IsFavorite(category.tab);
                    const bool full = !favorite && favorites.size() >= 3;
                    ImGui::PushStyleColor(ImGuiCol_Button, IM_COL32(0, 0, 0, 0));
                    ImGui::PushStyleColor(ImGuiCol_Text, favorite ? IM_COL32(0xFF, 0xD2, 0x4A, 255)
                                                                  : ImGui::GetColorU32(ImGuiCol_TextDisabled));
                    ImGui::BeginDisabled(full);
                    const bool clicked = ImGui::Button(favorite ? ICON_MS_STAR "##fav_page" : ICON_MS_STAR_OUTLINE "##fav_page");
                    ImGui::EndDisabled();
                    ImGui::PopStyleColor(2);
                    if (full) {
                        if (ImGui::IsItemHovered(ImGuiHoveredFlags_AllowWhenDisabled)) {
                            ImGui::PushFont(imguiData->fonts.sansSerif.regular, imguiData->fontSizes.medium);
                            ImGui::SetTooltip("%s", TR("Você já tem 3 favoritos.\nClique na estrela de um deles para desmarcar antes."));
                            ImGui::PopFont();
                        }
                    } else {
                        if (ImGui::IsItemHovered()) {
                            ImGui::PushFont(imguiData->fonts.sansSerif.regular, imguiData->fontSizes.medium);
                            ImGui::SetTooltip("%s", favorite ? TR("Tirar dos favoritos") : TR("Favoritar (aparece no rodapé da biblioteca)"));
                            ImGui::PopFont();
                        }
                        if (clicked) {
                            auto &settings = m_context.serviceLocator.GetRequired<Settings>();
                            if (favorite) {
                                std::erase(favorites, (int)category.tab);
                            } else {
                                favorites.push_back((int)category.tab);
                            }
                            settings.MakeDirty();
                        }
                    }
                }
                ImGui::PopFont();
                ImGui::Separator();
                ImGui::Spacing();
                break;
            }
        }

        switch (m_currentTab) {
        case SettingsTab::General: m_generalSettingsView.Display(); break;
        case SettingsTab::Profiles: m_profilesSettingsView.Display(); break;
        case SettingsTab::GUI: m_guiSettingsView.Display(); break;
        case SettingsTab::Hotkeys: m_hotkeysSettingsView.Display(); break;
        case SettingsTab::System: m_systemSettingsView.Display(); break;
        case SettingsTab::IPL: m_iplSettingsView.Display(); break;
        case SettingsTab::Input: m_inputSettingsView.Display(); break;
        case SettingsTab::Video: m_videoSettingsView.Display(); break;
        case SettingsTab::Audio: m_audioSettingsView.Display(); break;
        case SettingsTab::Cartridge: m_cartSettingsView.Display(); break;
        case SettingsTab::CDBlock: m_cdblockSettingsView.Display(); break;
        case SettingsTab::Tweaks: m_tweaksSettingsView.Display(); break;
        default: break;
        }
    }
    ImGui::EndChild();
}

} // namespace app::ui
