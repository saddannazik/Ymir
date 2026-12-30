#include "cheats_window.hpp"

#include <app/events/emu_event_factory.hpp>
#include <app/i18n.hpp>
#include <app/imgui_data.hpp>
#include <app/services/save_state_service.hpp>
#include <app/ui/fonts/IconsMaterialSymbols.h>
#include <app/ui/theme.hpp>

#ifdef _WIN32
    #include <app/game_shortcut.hpp>
#endif

#include <SDL3/SDL_misc.h>

#include <misc/cpp/imgui_stdlib.h>

#include <fmt/format.h>

#include <algorithm>
#include <system_error>

namespace app::ui {

namespace {

    std::string ToUTF8(const std::filesystem::path &path) {
        const std::u8string u8 = path.u8string();
        return std::string(u8.begin(), u8.end());
    }

    // First code of the cheat for the list ("1606A2F4 0009 +2")
    std::string CodePreview(const std::string &codes) {
        std::string first;
        size_t pos = 0;
        while (pos < codes.size()) {
            size_t end = codes.find('\n', pos);
            if (end == std::string::npos) {
                end = codes.size();
            }
            std::string line = codes.substr(pos, end - pos);
            line.erase(0, line.find_first_not_of(" \t\r"));
            line.erase(line.find_last_not_of(" \t\r") + 1);
            if (!line.empty()) {
                first = line;
                break;
            }
            pos = end + 1;
        }
        const int count = cheats::CountCodes(codes);
        if (count > 1) {
            return fmt::format("{} +{}", first, count - 1);
        }
        return first;
    }

    // Pink button in the Saturn Branco mode, accent-colored in the others
    bool AccentButton(const char *label) {
        const auto &p = theme::Current();
        ImGui::PushStyleColor(ImGuiCol_Button, p.accent);
        ImGui::PushStyleColor(ImGuiCol_ButtonHovered, p.accentBright);
        ImGui::PushStyleColor(ImGuiCol_ButtonActive, p.accent);
        ImGui::PushStyleColor(ImGuiCol_Text, ImVec4(1, 1, 1, 1));
        const bool clicked = ImGui::Button(label);
        ImGui::PopStyleColor(4);
        return clicked;
    }

} // namespace

CheatsWindow::CheatsWindow(SharedContext &context)
    : WindowBase(context) {

    m_windowConfig.name = "Cheats";
    m_windowConfig.fixedCentered = true;
    m_windowConfig.flags = ImGuiWindowFlags_AlwaysAutoResize;
}

std::filesystem::path CheatsWindow::FileFor(const std::filesystem::path &discPath) const {
    return m_context.profile.GetPath(ProfilePath::BackupMemory) / "Cheats" /
           (services::SaveStatesFolderName(discPath) + ".txt");
}

void CheatsWindow::OpenFor(const std::filesystem::path &discPath) {
    if (discPath.empty()) {
        return;
    }
    m_target = discPath;
    m_data = cheats::Load(FileFor(discPath));
    m_selected = -1;
    Open = true;
    RequestFocus();
}

void CheatsWindow::Sync() {
    const auto &current = m_context.state.loadedDiscImagePath;
    if (m_runningSynced && current == m_running) {
        return;
    }
    m_runningSynced = true;
    m_running = current;
    m_runningData = current.empty() ? cheats::GameCheats{} : cheats::Load(FileFor(current));
    PushRunning();
}

void CheatsWindow::PushRunning() {
    std::vector<cheats::Op> ops = m_running.empty() ? std::vector<cheats::Op>{} : cheats::Compile(m_runningData);
    m_context.EnqueueEvent(events::emu::RunFunction(
        [ops = std::move(ops)](SharedContext &ctx) mutable { ctx.activeCheats = std::move(ops); }));
}

void CheatsWindow::SaveTarget() {
    if (m_target.empty()) {
        return;
    }
    const auto file = FileFor(m_target);
    std::error_code ec{};
    if (!m_data.list.empty() || std::filesystem::exists(file, ec)) {
        if (!cheats::Save(file, m_data)) {
            m_context.DisplayMessage(TR("Não foi possível salvar os cheats."));
        }
    }
    // Changes to the game being played count right away
    if (!m_running.empty() && m_target == m_running) {
        m_runningData = m_data;
        PushRunning();
    }
}

void CheatsWindow::PrepareWindow() {
    m_windowConfig.name = fmt::format("{}###cheats_window", TR("Cheats"));
}

void CheatsWindow::DrawContents() {
    const float fontSize = ImGui::GetFontSize();
    const auto &palette = theme::Current();
    const float width = fontSize * 34.0f;

    // ---- Header: the game's cover (as in the library) and its name ----
    {
        const float boxH = fontSize * 5.0f;
        const ImVec2 boxSize(boxH * 0.75f, boxH);
        std::string title = ToUTF8(m_target.stem());
        if (drawCover) {
            const std::string libraryTitle = drawCover(m_target, boxSize);
            if (!libraryTitle.empty()) {
                title = libraryTitle;
            }
        } else {
            const ImVec2 pos = ImGui::GetCursorScreenPos();
            ImGui::GetWindowDrawList()->AddRectFilled(pos, ImVec2(pos.x + boxSize.x, pos.y + boxSize.y),
                                                      ImGui::GetColorU32(palette.accent), fontSize * 0.25f);
            ImGui::Dummy(boxSize);
        }
        ImGui::SameLine(0.0f, fontSize * 0.8f);
        ImGui::BeginGroup();
        ImGui::Dummy(ImVec2(0.0f, (boxSize.y - fontSize * 2.6f) * 0.5f));
        ImGui::PushFont(nullptr, ImGui::GetStyle().FontSizeBase * 1.15f);
        ImGui::TextUnformatted(title.c_str());
        ImGui::PopFont();
        ImGui::TextDisabled("%s", TR("Códigos no formato Action Replay (Pro Action Replay do Saturn)"));
        ImGui::EndGroup();
    }
    ImGui::Spacing();

    if (ImGui::Checkbox(TR("Ativar cheats neste jogo"), &m_data.enabled)) {
        SaveTarget();
    }

    // ---- List ----
    int openEditFor = -2;
    const float rowH = ImGui::GetFrameHeight() + ImGui::GetStyle().ItemSpacing.y;
    const float listH = rowH * 8.0f + ImGui::GetStyle().WindowPadding.y * 2.0f;
    if (ImGui::BeginChild("##cheat_list", ImVec2(width, listH), ImGuiChildFlags_Borders)) {
        if (m_data.list.empty()) {
            ImGui::TextDisabled("%s", TR("Nenhum cheat ainda. Clique em Adicionar para colocar um código."));
        }
        ImGui::BeginDisabled(!m_data.enabled);
        for (int i = 0; i < static_cast<int>(m_data.list.size()); ++i) {
            auto &cheat = m_data.list[i];
            ImGui::PushID(i);
            if (ImGui::Checkbox("##on", &cheat.enabled)) {
                SaveTarget();
            }
            ImGui::SameLine();
            const std::string preview = CodePreview(cheat.codes);
            const float previewW = ImGui::CalcTextSize(preview.c_str()).x;
            const ImVec2 rowPos = ImGui::GetCursorScreenPos();
            if (ImGui::Selectable(cheat.name.c_str(), m_selected == i, ImGuiSelectableFlags_AllowDoubleClick,
                                  ImVec2(0.0f, ImGui::GetFrameHeight()))) {
                m_selected = i;
                if (ImGui::IsMouseDoubleClicked(ImGuiMouseButton_Left)) {
                    openEditFor = i;
                }
            }
            const float right = ImGui::GetWindowPos().x + ImGui::GetWindowContentRegionMax().x;
            ImGui::GetWindowDrawList()->AddText(
                ImVec2(right - previewW - fontSize * 0.4f,
                       rowPos.y + (ImGui::GetFrameHeight() - ImGui::GetTextLineHeight()) * 0.5f),
                ImGui::GetColorU32(ImGuiCol_TextDisabled), preview.c_str());
            ImGui::PopID();
        }
        ImGui::EndDisabled();
    }
    ImGui::EndChild();

    // ---- Buttons ----
    if (AccentButton(fmt::format("{} {}", ICON_MS_ADD, TR("Adicionar")).c_str())) {
        openEditFor = -1;
    }
    const bool hasSelection = m_selected >= 0 && m_selected < static_cast<int>(m_data.list.size());
    ImGui::SameLine();
    ImGui::BeginDisabled(!hasSelection);
    if (ImGui::Button(TR("Editar"))) {
        openEditFor = m_selected;
    }
    ImGui::SameLine();
    if (ImGui::Button(TR("Remover"))) {
        m_data.list.erase(m_data.list.begin() + m_selected);
        m_selected = -1;
        SaveTarget();
    }
    ImGui::EndDisabled();
    {
        const char *folderLabel = TR("Abrir pasta");
        const float w = ImGui::CalcTextSize(folderLabel).x + ImGui::GetStyle().FramePadding.x * 2.0f;
        ImGui::SameLine(width - w + ImGui::GetStyle().WindowPadding.x);
        if (ImGui::Button(folderLabel)) {
            const auto folder = FileFor(m_target).parent_path();
            std::error_code ec{};
            std::filesystem::create_directories(folder, ec);
#ifdef _WIN32
            if (!OpenFolderInExplorer(folder))
#endif
            {
                SDL_OpenURL(("file:///" + ToUTF8(folder)).c_str());
            }
        }
    }

    ImGui::TextDisabled("%s", TR("Marcar/desmarcar vale na hora, com o jogo rodando. Os cheats ficam salvos por jogo."));
    if (m_running.empty() || m_running != m_target) {
        ImGui::TextDisabled("%s", TR("Este jogo não está aberto: os cheats valem quando ele for aberto."));
    }

    if (openEditFor != -2) {
        m_editIndex = openEditFor;
        if (openEditFor >= 0) {
            m_editName = m_data.list[openEditFor].name;
            m_editCodes = m_data.list[openEditFor].codes;
        } else {
            m_editName.clear();
            m_editCodes.clear();
        }
        m_openEditor = true;
    }
    DrawEditor();
}

void CheatsWindow::DrawEditor() {
    if (m_openEditor) {
        ImGui::OpenPopup("##cheat_editor");
        m_openEditor = false;
    }
    const float fontSize = ImGui::GetFontSize();
    const ImGuiViewport *vp = ImGui::GetMainViewport();
    ImGui::SetNextWindowPos(ImVec2(vp->WorkPos.x + vp->WorkSize.x * 0.5f, vp->WorkPos.y + vp->WorkSize.y * 0.5f),
                            ImGuiCond_Always, ImVec2(0.5f, 0.5f));
    if (!ImGui::BeginPopupModal("##cheat_editor", nullptr,
                                ImGuiWindowFlags_AlwaysAutoResize | ImGuiWindowFlags_NoTitleBar |
                                    ImGuiWindowFlags_NoMove)) {
        return;
    }
    const float width = fontSize * 26.0f;

    ImGui::PushFont(nullptr, ImGui::GetStyle().FontSizeBase * 1.1f);
    ImGui::TextUnformatted(m_editIndex < 0 ? TR("Adicionar cheat") : TR("Editar cheat"));
    ImGui::PopFont();
    ImGui::Separator();

    ImGui::TextUnformatted(TR("Nome"));
    ImGui::SetNextItemWidth(width);
    if (ImGui::IsWindowAppearing()) {
        ImGui::SetKeyboardFocusHere();
    }
    ImGui::InputText("##cheat_name", &m_editName);

    ImGui::TextUnformatted(TR("Códigos"));
    ImGui::SameLine();
    ImGui::TextDisabled("%s", TR("(um por linha)"));
    ImGui::InputTextMultiline("##cheat_codes", &m_editCodes, ImVec2(width, fontSize * 8.0f));

    const int invalidLine = cheats::FindInvalidLine(m_editCodes);
    const int codeCount = cheats::CountCodes(m_editCodes);
    const bool nameOk = m_editName.find_first_not_of(" \t") != std::string::npos;
    if (invalidLine > 0) {
        ImGui::PushStyleColor(ImGuiCol_Text, theme::Current().accent);
        ImGui::PushTextWrapPos(ImGui::GetCursorPosX() + width);
        ImGui::TextWrapped("%s", fmt::format(fmt::runtime(TR("Linha {}: código inválido (use 8 dígitos, espaço e 4 "
                                                               "dígitos, ex.: 1606A1C0 0300)")),
                                             invalidLine)
                                     .c_str());
        ImGui::PopTextWrapPos();
        ImGui::PopStyleColor();
    } else if (codeCount == 0) {
        ImGui::TextDisabled("%s", TR("Digite pelo menos um código."));
    } else if (!nameOk) {
        ImGui::TextDisabled("%s", TR("Digite um nome para o cheat."));
    } else {
        ImGui::TextDisabled("%s", fmt::format(fmt::runtime(TR("{} código(s) válido(s)")), codeCount).c_str());
    }

    ImGui::Spacing();
    const ImGuiStyle &style = ImGui::GetStyle();
    const char *cancelLabel = TR("Cancelar");
    const char *saveLabel = TR("Salvar");
    const float buttonsW = ImGui::CalcTextSize(cancelLabel).x + ImGui::CalcTextSize(saveLabel).x +
                           style.FramePadding.x * 4.0f + style.ItemSpacing.x;
    ImGui::SetCursorPosX(ImGui::GetCursorPosX() + width - buttonsW);
    if (ImGui::Button(cancelLabel) || ImGui::IsKeyPressed(ImGuiKey_Escape)) {
        ImGui::CloseCurrentPopup();
    }
    ImGui::SameLine();
    const bool canSave = invalidLine == 0 && codeCount > 0 && nameOk;
    ImGui::BeginDisabled(!canSave);
    if (AccentButton(saveLabel)) {
        cheats::Cheat cheat{.name = m_editName, .enabled = true, .codes = m_editCodes};
        // Trims the name
        cheat.name.erase(0, cheat.name.find_first_not_of(" \t"));
        cheat.name.erase(cheat.name.find_last_not_of(" \t") + 1);
        if (m_editIndex >= 0 && m_editIndex < static_cast<int>(m_data.list.size())) {
            cheat.enabled = m_data.list[m_editIndex].enabled;
            m_data.list[m_editIndex] = std::move(cheat);
            m_selected = m_editIndex;
        } else {
            m_data.list.push_back(std::move(cheat));
            m_selected = static_cast<int>(m_data.list.size()) - 1;
        }
        SaveTarget();
        ImGui::CloseCurrentPopup();
    }
    ImGui::EndDisabled();

    ImGui::EndPopup();
}

} // namespace app::ui
