#include "cheats_window.hpp"

#include <app/game_files.hpp>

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
    bool AccentButton(const char *label, ImVec2 size = ImVec2(0.0f, 0.0f)) {
        const auto &p = theme::Current();
        ImGui::PushStyleColor(ImGuiCol_Button, p.accent);
        ImGui::PushStyleColor(ImGuiCol_ButtonHovered, p.accentBright);
        ImGui::PushStyleColor(ImGuiCol_ButtonActive, p.accent);
        ImGui::PushStyleColor(ImGuiCol_Text, ImVec4(1, 1, 1, 1));
        const bool clicked = ImGui::Button(label, size);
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

CheatsWindow::~CheatsWindow() {
    if (m_downloadThread.joinable()) {
        m_downloadThread.join();
    }
}

std::filesystem::path CheatsWindow::FileFor(const std::filesystem::path &discPath) const {
    // Visionmir: found by the disc code too, when the game file has another name (e.g. on another PC)
    return game_files::Find(m_context.profile.GetPath(ProfilePath::BackupMemory) / "Cheats", discPath);
}

void CheatsWindow::OpenFor(const std::filesystem::path &discPath) {
    if (discPath.empty()) {
        return;
    }
    m_target = discPath;
    m_data = cheats::Load(FileFor(discPath));
    m_saved = m_data;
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

int CheatsWindow::CountChanges(std::vector<char> *changedRows) const {
    int changes = m_data.enabled != m_saved.enabled ? 1 : 0;
    if (changedRows) {
        changedRows->assign(m_data.list.size(), 0);
    }
    for (size_t i = 0; i < m_data.list.size(); ++i) {
        const auto &cheat = m_data.list[i];
        const auto it = std::find_if(m_saved.list.begin(), m_saved.list.end(),
                                     [&](const cheats::Cheat &c) { return c.codes == cheat.codes; });
        const bool changed = it == m_saved.list.end() || it->name != cheat.name || it->enabled != cheat.enabled;
        if (changed) {
            ++changes;
            if (changedRows) {
                (*changedRows)[i] = 1;
            }
        }
    }
    for (const auto &old : m_saved.list) {
        if (std::none_of(m_data.list.begin(), m_data.list.end(),
                         [&](const cheats::Cheat &c) { return c.codes == old.codes; })) {
            ++changes; // removed
        }
    }
    return changes;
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
        m_targetTitle = title;
        ImGui::PushFont(nullptr, ImGui::GetStyle().FontSizeBase * 1.15f);
        ImGui::TextUnformatted(title.c_str());
        ImGui::PopFont();
        {
            int on = 0;
            for (const auto &cheat : m_data.list) {
                on += cheat.enabled ? 1 : 0;
            }
            ImGui::TextDisabled("%s", fmt::format(fmt::runtime(TR("{} cheats · {} ligados")), m_data.list.size(), on).c_str());
            ImGui::SetItemTooltip("%s", TR("Códigos no formato Action Replay (Pro Action Replay do Saturn)"));
        }
        ImGui::EndGroup();
    }
    ImGui::Spacing();

    if (ImGui::Checkbox(TR("Ativar cheats neste jogo"), &m_data.enabled)) {
        // (saved on OK)
    }

    // ---- List ----
    int openEditFor = -2;
    const float rowH = ImGui::GetFrameHeight() + ImGui::GetStyle().ItemSpacing.y;
    const float listH = rowH * 8.0f + ImGui::GetStyle().WindowPadding.y * 2.0f;
    std::vector<char> changedRows;
    const int changes = CountChanges(&changedRows);
    if (ImGui::BeginChild("##cheat_list", ImVec2(width, listH), ImGuiChildFlags_Borders)) {
        if (m_data.list.empty()) {
            ImGui::TextDisabled("%s", TR("Nenhum cheat ainda. Clique em Adicionar para colocar um código."));
        }
        ImGui::BeginDisabled(!m_data.enabled);
        for (int i = 0; i < static_cast<int>(m_data.list.size()); ++i) {
            auto &cheat = m_data.list[i];
            ImGui::PushID(i);
            if (ImGui::Checkbox("##on", &cheat.enabled)) {
                // (saved on OK)
            }
            ImGui::SameLine();
            const std::string preview = CodePreview(cheat.codes);
            const float previewW = ImGui::CalcTextSize(preview.c_str()).x;
            const ImVec2 rowPos = ImGui::GetCursorScreenPos();
            const bool rowChanged = i < static_cast<int>(changedRows.size()) && changedRows[i] != 0;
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
            // Visionmir: "• mudado" after the name of a cheat with changes not saved yet
            if (rowChanged) {
                const char *mark = TR("• mudado");
                ImGui::GetWindowDrawList()->AddText(
                    ImVec2(rowPos.x + ImGui::CalcTextSize(cheat.name.c_str()).x + fontSize * 0.6f,
                           rowPos.y + (ImGui::GetFrameHeight() - ImGui::GetTextLineHeight()) * 0.5f),
                    palette.accent, mark);
            }
            ImGui::PopID();
        }
        ImGui::EndDisabled();
    }
    ImGui::EndChild();

    // ---- Buttons ----
    if (AccentButton(fmt::format("{} {}", ICON_MS_ADD, TR("Adicionar")).c_str())) {
        openEditFor = -1;
    }
    ImGui::SameLine();
    if (ImGui::Button(fmt::format("{} {}", ICON_MS_TRAVEL_EXPLORE, TR("Procurar online")).c_str())) {
        OpenOnline();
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
        // (saved on OK)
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

    if (m_running.empty() || m_running != m_target) {
        ImGui::TextDisabled("%s", TR("Este jogo não está aberto: os cheats valem quando ele for aberto."));
    }

    // ---- Footer: changes not saved, Cancelar, OK ----
    {
        const ImGuiStyle &style = ImGui::GetStyle();
        ImGui::Spacing();
        ImGui::Separator();
        ImGui::Spacing();
        ImGui::AlignTextToFramePadding();
        if (changes > 0) {
            ImGui::PushStyleColor(ImGuiCol_Text, palette.accent);
            ImGui::TextUnformatted(changes == 1
                                       ? TR("1 mudança não salva")
                                       : fmt::format(fmt::runtime(TR("{} mudanças não salvas")), changes).c_str());
            ImGui::PopStyleColor();
        } else {
            ImGui::Dummy(ImVec2(0.0f, ImGui::GetFrameHeight()));
        }
        const char *cancelLabel = TR("Cancelar");
        const char *okLabel = "OK";
        const float okW = std::max(ImGui::CalcTextSize(okLabel).x + style.FramePadding.x * 2.0f, fontSize * 5.0f);
        const float cancelW = ImGui::CalcTextSize(cancelLabel).x + style.FramePadding.x * 2.0f;
        ImGui::SameLine(width - okW - cancelW - style.ItemSpacing.x + style.WindowPadding.x);
        if (ImGui::Button(cancelLabel)) {
            m_data = m_saved; // discards the changes
            m_selected = -1;
            Open = false;
        }
        ImGui::SameLine();
        if (AccentButton(okLabel, ImVec2(okW, 0.0f))) {
            SaveTarget();
            m_saved = m_data;
            Open = false;
        }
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
    DrawOnline();
}

// ---------------------------------------------------------------------------------------------------------------------
// Procurar online

void CheatsWindow::OpenOnline() {
    namespace online = cheats::online;
    const auto folder = FileFor(m_target).parent_path();
    if (!m_onlineLoaded) {
        m_onlineLoaded = online::LoadCache(folder, m_online);
    }
    if (!m_onlineLoaded && m_downloadState == DownloadIdle) {
        StartDownload();
    }
    const std::string name = m_targetTitle.empty() ? ToUTF8(m_target.stem()) : m_targetTitle;
    m_onlineQuery = online::CleanName(name);
    m_discRegion = online::RegionFromName(name);
    if (m_discRegion.empty()) {
        m_discRegion = online::RegionFromName(ToUTF8(m_target.stem()));
    }
    m_onlineError.clear();
    RunOnlineSearch();
    m_openOnline = true;
}

void CheatsWindow::RunOnlineSearch() {
    m_onlineResults = cheats::online::Search(m_online.games, m_onlineQuery, m_discRegion);
    m_onlineGame = m_onlineResults.empty() ? -1 : m_onlineResults.front();
    m_onlineChecked.assign(m_onlineGame >= 0 ? m_online.games[m_onlineGame].cheats.size() : 0, 0);
}

void CheatsWindow::StartDownload() {
    if (m_downloadState == DownloadRunning) {
        return;
    }
    if (m_downloadThread.joinable()) {
        m_downloadThread.join();
    }
    m_onlineError.clear();
    m_downloadState = DownloadRunning;
    m_downloadThread = std::thread([this] {
        std::string data;
        std::string error;
        const bool ok = cheats::online::Download(data, error);
        {
            std::unique_lock lock{m_downloadMutex};
            m_downloadData = std::move(data);
            m_downloadError = std::move(error);
        }
        m_downloadState = ok ? DownloadDone : DownloadFailed;
    });
}

void CheatsWindow::PollDownload() {
    const int state = m_downloadState;
    if (state != DownloadDone && state != DownloadFailed) {
        return;
    }
    if (m_downloadThread.joinable()) {
        m_downloadThread.join();
    }
    std::string data;
    std::string error;
    {
        std::unique_lock lock{m_downloadMutex};
        data = std::move(m_downloadData);
        error = std::move(m_downloadError);
    }
    m_downloadState = DownloadIdle;
    if (state == DownloadFailed) {
        m_onlineError = fmt::format(fmt::runtime(TR("Não foi possível baixar a lista: {}")), error);
        return;
    }
    cheats::online::Database fresh{};
    if (cheats::online::SaveCache(FileFor(m_target).parent_path(), data, fresh)) {
        m_online = std::move(fresh);
        m_onlineLoaded = true;
        RunOnlineSearch();
    } else {
        m_onlineError = TR("A lista baixada veio num formato que não foi reconhecido (a página pode ter mudado).");
    }
}

void CheatsWindow::DrawOnline() {
    PollDownload();
    if (m_openOnline) {
        ImGui::OpenPopup("##cheats_online");
        m_openOnline = false;
    }
    const float fontSize = ImGui::GetFontSize();
    const ImGuiStyle &style = ImGui::GetStyle();
    const auto &palette = theme::Current();
    const ImGuiViewport *vp = ImGui::GetMainViewport();
    ImGui::SetNextWindowPos(ImVec2(vp->WorkPos.x + vp->WorkSize.x * 0.5f, vp->WorkPos.y + vp->WorkSize.y * 0.5f),
                            ImGuiCond_Always, ImVec2(0.5f, 0.5f));
    if (!ImGui::BeginPopupModal("##cheats_online", nullptr,
                                ImGuiWindowFlags_AlwaysAutoResize | ImGuiWindowFlags_NoTitleBar |
                                    ImGuiWindowFlags_NoMove)) {
        return;
    }
    const float width = std::min(fontSize * 46.0f, vp->WorkSize.x - fontSize * 4.0f);
    const bool downloading = m_downloadState == DownloadRunning;

    ImGui::PushFont(nullptr, style.FontSizeBase * 1.1f);
    ImGui::TextUnformatted(TR("Procurar cheats online"));
    ImGui::PopFont();
    ImGui::Separator();

    // ---- Search ----
    {
        const std::string refreshLabel = fmt::format("{} {}", ICON_MS_REFRESH, TR("Atualizar lista"));
        const float refreshW = ImGui::CalcTextSize(refreshLabel.c_str()).x + style.FramePadding.x * 2.0f;
        ImGui::SetNextItemWidth(width - refreshW - style.ItemSpacing.x);
        if (ImGui::IsWindowAppearing()) {
            ImGui::SetKeyboardFocusHere();
        }
        if (ImGui::InputTextWithHint("##online_query",
                                     fmt::format("{} {}", ICON_MS_SEARCH, TR("Nome do jogo")).c_str(),
                                     &m_onlineQuery)) {
            RunOnlineSearch();
        }
        ImGui::SameLine();
        ImGui::BeginDisabled(downloading);
        if (ImGui::Button(refreshLabel.c_str())) {
            StartDownload();
        }
        ImGui::EndDisabled();
    }
    if (downloading) {
        ImGui::TextDisabled("%s", TR("Baixando a lista de cheats..."));
    } else if (!m_onlineError.empty()) {
        ImGui::PushStyleColor(ImGuiCol_Text, palette.accent);
        ImGui::PushTextWrapPos(ImGui::GetCursorPosX() + width);
        ImGui::TextWrapped("%s", m_onlineError.c_str());
        ImGui::PopTextWrapPos();
        ImGui::PopStyleColor();
    } else if (m_onlineLoaded) {
        ImGui::TextDisabled("%s", fmt::format(fmt::runtime(TR("Lista baixada em {} · {} jogos · {} códigos")),
                                              m_online.downloadDate.empty() ? "?" : m_online.downloadDate,
                                              m_online.games.size(), m_online.codeCount)
                                      .c_str());
    } else {
        ImGui::TextDisabled(" ");
    }

    // ---- Games found / cheats of the selected game ----
    const float listH = fontSize * 15.0f;
    const float leftW = width * 0.4f;
    const float rightW = width - leftW - style.ItemSpacing.x;
    auto badge = [&](ImDrawList *dl, ImVec2 rightTop, const std::string &region) -> float {
        if (region.empty()) {
            return 0.0f;
        }
        ImGui::PushFont(nullptr, style.FontSizeBase * 0.8f);
        const ImVec2 ts = ImGui::CalcTextSize(region.c_str());
        const float padX = ImGui::GetFontSize() * 0.5f;
        const float w = ts.x + padX * 2.0f;
        const float h = ts.y + 2.0f;
        const ImVec2 min(rightTop.x - w, rightTop.y);
        const ImU32 color = region == "JAPAN" ? IM_COL32(0x2B, 0x2B, 0x2E, 255) : IM_COL32(0x3B, 0x5C, 0xB8, 255);
        dl->AddRectFilled(min, ImVec2(min.x + w, min.y + h), color, h * 0.5f);
        dl->AddText(ImVec2(min.x + padX, min.y + 1.0f), IM_COL32_WHITE, region.c_str());
        ImGui::PopFont();
        return w;
    };

    ImGui::TextDisabled("%s", TR("JOGOS ENCONTRADOS"));
    ImGui::SameLine(leftW + style.ItemSpacing.x + style.WindowPadding.x);
    const cheats::online::OnlineGame *game =
        m_onlineGame >= 0 && m_onlineGame < static_cast<int>(m_online.games.size()) ? &m_online.games[m_onlineGame]
                                                                                       : nullptr;
    if (game != nullptr) {
        ImGui::TextDisabled("%s", fmt::format(fmt::runtime(TR("CHEATS DE {}")), game->title).c_str());
    } else {
        ImGui::TextDisabled("%s", TR("CHEATS"));
    }

    if (ImGui::BeginChild("##online_games", ImVec2(leftW, listH), ImGuiChildFlags_Borders)) {
        if (m_onlineLoaded && m_onlineResults.empty()) {
            ImGui::PushTextWrapPos(0.0f);
            ImGui::TextDisabled("%s", TR("Nenhum jogo encontrado. Tente outro nome (ex.: o nome americano)."));
            ImGui::PopTextWrapPos();
        }
        const int shown = std::min<int>(static_cast<int>(m_onlineResults.size()), 300);
        for (int r = 0; r < shown; ++r) {
            const int index = m_onlineResults[r];
            const auto &g = m_online.games[index];
            ImGui::PushID(index);
            const ImVec2 pos = ImGui::GetCursorScreenPos();
            const float rowW = ImGui::GetContentRegionAvail().x;
            const float rowH = ImGui::GetFrameHeight();
            if (ImGui::Selectable("##game", m_onlineGame == index, 0, ImVec2(rowW, rowH))) {
                m_onlineGame = index;
                m_onlineChecked.assign(g.cheats.size(), 0);
            }
            ImGui::SetItemTooltip("%s", g.title.c_str());
            ImDrawList *dl = ImGui::GetWindowDrawList();
            const float textY = pos.y + (rowH - ImGui::GetTextLineHeight()) * 0.5f;
            const std::string count = fmt::format("{}", g.cheats.size());
            const float countW = ImGui::CalcTextSize(count.c_str()).x;
            const float right = pos.x + rowW - style.FramePadding.x;
            dl->AddText(ImVec2(right - countW, textY), ImGui::GetColorU32(ImGuiCol_TextDisabled), count.c_str());
            const float badgeW =
                badge(dl, ImVec2(right - countW - fontSize * 0.5f, pos.y + rowH * 0.18f), g.region);
            const float textRight = right - countW - fontSize * 0.5f - badgeW - fontSize * 0.4f;
            dl->PushClipRect(pos, ImVec2(textRight, pos.y + rowH), true);
            dl->AddText(ImVec2(pos.x + style.FramePadding.x, textY), ImGui::GetColorU32(ImGuiCol_Text), g.title.c_str());
            dl->PopClipRect();
            ImGui::PopID();
        }
    }
    ImGui::EndChild();
    ImGui::SameLine();
    int checkedCount = 0;
    if (ImGui::BeginChild("##online_cheats", ImVec2(rightW, listH), ImGuiChildFlags_Borders)) {
        if (game != nullptr) {
            if (m_onlineChecked.size() != game->cheats.size()) {
                m_onlineChecked.assign(game->cheats.size(), 0);
            }
            const bool allChecked =
                std::all_of(m_onlineChecked.begin(), m_onlineChecked.end(), [](char c) { return c != 0; });
            if (ImGui::SmallButton(allChecked ? TR("Desmarcar todos") : TR("Marcar todos"))) {
                std::fill(m_onlineChecked.begin(), m_onlineChecked.end(), allChecked ? 0 : 1);
            }
            for (size_t i = 0; i < game->cheats.size(); ++i) {
                const auto &cheat = game->cheats[i];
                ImGui::PushID(static_cast<int>(i));
                bool checked = m_onlineChecked[i] != 0;
                const ImVec2 rowPos = ImGui::GetCursorScreenPos();
                if (ImGui::Checkbox(cheat.name.c_str(), &checked)) {
                    m_onlineChecked[i] = checked ? 1 : 0;
                }
                ImGui::SetItemTooltip("%s", cheat.codes.c_str());
                const std::string preview = CodePreview(cheat.codes);
                const float previewW = ImGui::CalcTextSize(preview.c_str()).x;
                const float right = ImGui::GetWindowPos().x + ImGui::GetWindowContentRegionMax().x;
                const float nameRight = rowPos.x + ImGui::GetFrameHeight() + style.ItemInnerSpacing.x +
                                        ImGui::CalcTextSize(cheat.name.c_str()).x;
                if (nameRight + fontSize < right - previewW) {
                    ImGui::GetWindowDrawList()->AddText(
                        ImVec2(right - previewW, rowPos.y + style.FramePadding.y),
                        ImGui::GetColorU32(ImGuiCol_TextDisabled), preview.c_str());
                }
                ImGui::PopID();
            }
        } else if (!downloading && !m_onlineLoaded) {
            ImGui::TextDisabled("%s", TR("A lista ainda não foi baixada."));
        }
    }
    ImGui::EndChild();
    for (char c : m_onlineChecked) {
        checkedCount += c != 0 ? 1 : 0;
    }

    // ---- Region warning ----
    if (game != nullptr && !game->region.empty() && !m_discRegion.empty() && game->region != m_discRegion) {
        ImGui::PushStyleColor(ImGuiCol_Text, palette.light ? IM_COL32(0x8A, 0x60, 0x00, 255)
                                                           : IM_COL32(0xFF, 0xD3, 0x6A, 255));
        ImGui::PushTextWrapPos(ImGui::GetCursorPosX() + width);
        ImGui::TextWrapped("%s %s", ICON_MS_WARNING,
                           fmt::format(fmt::runtime(TR("O seu disco é {}. Códigos de outra região ({}) normalmente "
                                                       "não funcionam.")),
                                       m_discRegion, game->region)
                               .c_str());
        ImGui::PopTextWrapPos();
        ImGui::PopStyleColor();
    }

    // ---- Footer ----
    ImGui::Spacing();
    const char *closeLabel = TR("Fechar");
    const std::string addLabel = fmt::format(fmt::runtime(TR("Adicionar {} selecionado(s)")), checkedCount);
    const float buttonsW = ImGui::CalcTextSize(closeLabel).x + ImGui::CalcTextSize(addLabel.c_str()).x +
                           style.FramePadding.x * 4.0f + style.ItemSpacing.x;
    const float footerY = ImGui::GetCursorPosY();
    ImGui::SetCursorPosY(footerY + style.FramePadding.y);
    ImGui::PushFont(nullptr, style.FontSizeBase * 0.85f);
    ImGui::TextDisabled("%s %s", TR("Códigos:"), cheats::online::kCredits);
    ImGui::PopFont();
    ImGui::SameLine();
    ImGui::SetCursorPos(ImVec2(style.WindowPadding.x + width - buttonsW, footerY));
    if (ImGui::Button(closeLabel) || ImGui::IsKeyPressed(ImGuiKey_Escape)) {
        ImGui::CloseCurrentPopup();
    }
    ImGui::SameLine();
    ImGui::BeginDisabled(checkedCount == 0 || game == nullptr);
    if (AccentButton(addLabel.c_str()) && game != nullptr) {
        for (size_t i = 0; i < game->cheats.size(); ++i) {
            if (m_onlineChecked[i] == 0) {
                continue;
            }
            const auto &src = game->cheats[i];
            const bool duplicate = std::any_of(m_data.list.begin(), m_data.list.end(),
                                               [&](const cheats::Cheat &c) { return c.codes == src.codes; });
            if (!duplicate) {
                m_data.list.push_back({.name = src.name, .enabled = true, .codes = src.codes});
            }
        }
        m_selected = -1;
        // (saved on OK)
        ImGui::CloseCurrentPopup();
    }
    ImGui::EndDisabled();

    ImGui::EndPopup();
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
        // (saved on OK)
        ImGui::CloseCurrentPopup();
    }
    ImGui::EndDisabled();

    ImGui::EndPopup();
}

} // namespace app::ui
