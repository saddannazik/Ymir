#include "profiles_settings_view.hpp"

#include <app/events/gui_event_factory.hpp>
#include <app/i18n.hpp>
#include <app/imgui_data.hpp>
#include <app/ui/fonts/IconsMaterialSymbols.h>
#include <app/user_profiles.hpp>

#include <util/sdl_file_dialog.hpp>

#include <fmt/format.h>

#include <cstring>
#include <fstream>

namespace app::ui {

namespace {

    constexpr ImVec4 kColMuted{0.49f, 0.53f, 0.64f, 1.0f};
    constexpr ImVec4 kColDanger{0.97f, 0.44f, 0.44f, 1.0f};
    constexpr ImVec4 kColAccent{0.184f, 0.373f, 0.816f, 1.0f};
    constexpr ImVec4 kColAccentHover{0.239f, 0.482f, 1.0f, 1.0f};

    std::string ToUTF8(const std::filesystem::path &path) {
        const auto u8 = path.u8string();
        return std::string{u8.begin(), u8.end()};
    }

    // Keeps the name within 12 characters while typing
    int LimitNameCallback(ImGuiInputTextCallbackData *data) {
        if (data->EventFlag == ImGuiInputTextFlags_CallbackCharFilter) {
            const char c = static_cast<char>(data->EventChar < 128 ? data->EventChar : 'a');
            if (std::strchr("\\/:*?\"<>|", c) != nullptr && data->EventChar < 128) {
                return 1;
            }
            const char *buf = static_cast<const char *>(data->UserData);
            if (user_profiles::CountChars(buf) >= user_profiles::kMaxNameLength) {
                return 1;
            }
        }
        return 0;
    }

    std::string Trim(const char *text) {
        std::string s{text};
        while (!s.empty() && s.front() == ' ') {
            s.erase(s.begin());
        }
        while (!s.empty() && s.back() == ' ') {
            s.pop_back();
        }
        return s;
    }

} // namespace

ProfilesSettingsView::ProfilesSettingsView(SharedContext &context)
    : SettingsViewBase(context)
    , m_avatars(context) {}

void ProfilesSettingsView::PickPhoto(bool forSelected) {
    {
        std::lock_guard lock{m_pickMutex};
        m_pickedForSelected = forSelected;
    }
    m_context.EnqueueEvent(events::gui::OpenFile({
        .dialogTitle = TR("Escolher foto do perfil"),
        .defaultPath = {},
        .filters = {{TR("Imagens (*.png, *.jpg)"), "png;jpg;jpeg"}},
        .userdata = this,
        .callback = util::WrapSingleSelectionCallback<&ProfilesSettingsView::OnPhotoPicked,
                                                      &util::NoopCancelFileDialogCallback,
                                                      &ProfilesSettingsView::OnPhotoPickError>,
    }));
}

void ProfilesSettingsView::OnPhotoPicked(void *userdata, std::filesystem::path file, int) {
    auto *self = static_cast<ProfilesSettingsView *>(userdata);
    std::lock_guard lock{self->m_pickMutex};
    self->m_pickedPhoto = file;
    self->m_hasPick = true;
}

void ProfilesSettingsView::OnPhotoPickError(void *, const char *, int) {}

void ProfilesSettingsView::PickImportFile() {
    m_context.EnqueueEvent(events::gui::OpenFile({
        .dialogTitle = TR("Importar perfil"),
        .defaultPath = {},
        .filters = {{TR("Perfil do Visionmir (*.zip)"), "zip"}},
        .userdata = this,
        .callback = util::WrapSingleSelectionCallback<&ProfilesSettingsView::OnImportPicked,
                                                      &util::NoopCancelFileDialogCallback,
                                                      &ProfilesSettingsView::OnPhotoPickError>,
    }));
}

void ProfilesSettingsView::PickExportFile() {
    const std::string fileName = m_selected + " - perfil Visionmir.zip";
    m_context.EnqueueEvent(events::gui::SaveFile({
        .dialogTitle = TR("Exportar perfil"),
        .defaultPath = std::filesystem::path{std::u8string{fileName.begin(), fileName.end()}},
        .filters = {{TR("Perfil do Visionmir (*.zip)"), "zip"}},
        .userdata = this,
        .callback = util::WrapSingleSelectionCallback<&ProfilesSettingsView::OnExportPicked,
                                                      &util::NoopCancelFileDialogCallback,
                                                      &ProfilesSettingsView::OnPhotoPickError>,
    }));
}

void ProfilesSettingsView::OnImportPicked(void *userdata, std::filesystem::path file, int) {
    auto *self = static_cast<ProfilesSettingsView *>(userdata);
    std::lock_guard lock{self->m_pickMutex};
    self->m_pickedImport = std::move(file);
    self->m_hasImportPick = true;
}

void ProfilesSettingsView::OnExportPicked(void *userdata, std::filesystem::path file, int) {
    auto *self = static_cast<ProfilesSettingsView *>(userdata);
    std::lock_guard lock{self->m_pickMutex};
    self->m_pickedExport = std::move(file);
    self->m_hasExportPick = true;
}

void ProfilesSettingsView::PickFolder(FolderPurpose purpose) {
    {
        std::lock_guard lock{m_pickMutex};
        m_folderPurpose = purpose;
    }
    FolderDialogParams params{};
    params.dialogTitle = purpose == FolderPurpose::OpenProfile ? TR("Escolha a pasta do perfil")
                                                               : TR("Escolha para onde mover o perfil");
    params.userdata = this;
    params.callback = util::WrapSingleSelectionCallback<&ProfilesSettingsView::OnFolderPicked,
                                                        &util::NoopCancelFileDialogCallback,
                                                        &ProfilesSettingsView::OnPhotoPickError>;
    m_context.EnqueueEvent(events::gui::SelectFolder(std::move(params)));
}

void ProfilesSettingsView::OnFolderPicked(void *userdata, std::filesystem::path folder, int) {
    auto *self = static_cast<ProfilesSettingsView *>(userdata);
    std::lock_guard lock{self->m_pickMutex};
    self->m_pickedFolder = std::move(folder);
    self->m_hasFolderPick = true;
}

void ProfilesSettingsView::Display() {
    const YmirImGuiData *imguiData = GetYmirImGuiData();
    const float fontSize = ImGui::GetFontSize();
    const ImGuiStyle &style = ImGui::GetStyle();
    const std::string &current = m_context.profile.GetUserProfile();
    if (!m_selectedValid) {
        m_selected = current;
        m_selectedValid = true;
    }

    // A photo picked in the file dialog
    {
        std::lock_guard lock{m_pickMutex};
        if (m_hasPick) {
            m_hasPick = false;
            if (m_pickedForSelected) {
                std::string error;
                if (!user_profiles::SetPhoto(m_context, m_selected, m_pickedPhoto, error)) {
                    m_error = error;
                }
                m_avatars.Clear();
            } else {
                m_photo = m_pickedPhoto;
            }
        }
        // Visionmir: where to save the exported profile
        if (m_hasExportPick) {
            m_hasExportPick = false;
            std::filesystem::path zip = m_pickedExport;
            if (zip.extension().empty()) {
                zip += ".zip";
            }
            std::string error;
            if (user_profiles::Export(m_context, m_selected, zip, m_exportStates, error)) {
                m_error.clear();
                m_notice = fmt::format(fmt::runtime(TR("Perfil exportado para {}")), ToUTF8(zip.make_preferred()));
            } else {
                m_notice.clear();
                m_error = error;
            }
        }
        // Visionmir: .zip picked for "Importar perfil"
        if (m_hasImportPick) {
            m_hasImportPick = false;
            std::string error;
            m_notice.clear();
            if (profile_archive::Read(m_pickedImport, m_importInfo, error)) {
                m_importZip = m_pickedImport;
                std::snprintf(m_name, sizeof(m_name), "%s", m_importInfo.rootName.c_str());
                m_importPhoto.clear();
                if (!m_importInfo.photo.empty()) {
                    m_importPhoto = m_context.profile.GetPath(ProfilePath::PersistentState) / "import-avatar.png";
                    std::ofstream out{m_importPhoto, std::ios::binary | std::ios::trunc};
                    out.write(reinterpret_cast<const char *>(m_importInfo.photo.data()),
                              static_cast<std::streamsize>(m_importInfo.photo.size()));
                }
                m_avatars.Clear();
                m_error.clear();
                m_dialog = Dialog::Import;
                m_openDialog = true;
            } else {
                m_error = error;
            }
        }
        // Visionmir: a folder picked for "Mover perfil" or "Abrir perfil de uma pasta"
        if (m_hasFolderPick) {
            m_hasFolderPick = false;
            if (m_folderPurpose == FolderPurpose::MoveDestination) {
                m_moveDestParent = m_pickedFolder;
            } else {
                std::string name;
                std::string error;
                if (user_profiles::OpenFromFolder(m_context, m_pickedFolder, name, error)) {
                    m_selected = name;
                    m_error.clear();
                    m_avatars.Clear();
                } else {
                    m_error = error;
                }
            }
        }
    }

    ImGui::PushFont(imguiData->fonts.sansSerif.bold, imguiData->fontSizes.large);
    ImGui::SeparatorText(TR("Perfis"));
    ImGui::PopFont();
    ImGui::PushTextWrapPos(0.0f);
    ImGui::TextColored(kColMuted, "%s",
                       TR("Cada perfil tem os seus próprios saves (memória interna, cartucho e estados salvos). "
                          "Configurações e controles valem para todos."));
    ImGui::PopTextWrapPos();
    ImGui::Spacing();

    // ---- List ------------------------------------------------------------------------------------------------------
    const auto names = user_profiles::List(m_context);
    if (!m_selected.empty() && std::find(names.begin(), names.end(), m_selected) == names.end()) {
        m_selected.clear();
    }
    const float avatarSize = std::floor(fontSize * 2.6f);
    const float rowHeight = avatarSize + style.FramePadding.y * 2.0f;
    const float listHeight = std::min<float>((names.size() + 1) * (rowHeight + style.ItemSpacing.y) + style.WindowPadding.y * 2,
                                             fontSize * 22.0f);
    if (ImGui::BeginChild("##profiles_list", ImVec2(0, listHeight), ImGuiChildFlags_Borders)) {
        auto drawRow = [&](const std::string &name) {
            ImGui::PushID(name.empty() ? "##padrao" : name.c_str());
            const bool selected = m_selected == name;
            const ImVec2 rowPos = ImGui::GetCursorScreenPos();
            if (ImGui::Selectable("##row", selected, ImGuiSelectableFlags_AllowDoubleClick,
                                  ImVec2(0, rowHeight))) {
                m_selected = name;
                if (ImGui::IsMouseDoubleClicked(ImGuiMouseButton_Left)) {
                    user_profiles::RequestUse(m_context, name);
                }
            }
            const ImVec2 after = ImGui::GetCursorScreenPos();
            ImGui::SetCursorScreenPos(ImVec2(rowPos.x + style.FramePadding.x, rowPos.y + style.FramePadding.y));
            m_avatars.Draw(name, avatarSize, name == current);
            ImGui::SameLine(0.0f, fontSize * 0.8f);
            ImGui::BeginGroup();
            ImGui::Dummy(ImVec2(0, (avatarSize - fontSize * 2.4f) * 0.5f));
            ImGui::PushFont(imguiData->fonts.sansSerif.bold, 0.0f);
            ImGui::TextUnformatted(name.empty() ? TR("Padrão") : name.c_str());
            ImGui::PopFont();
            const bool external = user_profiles::IsExternal(m_context, name);
            const std::string folder =
                name.empty()  ? std::string{TR("Pasta Save\\ · foto do Visionmir")}
                : external ? ToUTF8(m_context.profile.GetUserProfileFolder(name).make_preferred())
                              : fmt::format("Save\\Profiles\\{}\\", name);
            ImGui::TextColored(kColMuted, "%s", folder.c_str());
            ImGui::EndGroup();
            float right = ImGui::GetWindowContentRegionMax().x + ImGui::GetWindowPos().x - style.ItemSpacing.x;
            if (name == current) {
                const char *tag = TR("em uso");
                const float tagW = ImGui::CalcTextSize(tag).x + fontSize;
                const ImVec2 tagPos(right - tagW, rowPos.y + (rowHeight - fontSize * 1.4f) * 0.5f);
                ImDrawList *dl = ImGui::GetWindowDrawList();
                dl->AddRectFilled(tagPos, ImVec2(tagPos.x + tagW, tagPos.y + fontSize * 1.4f),
                                  IM_COL32(0x1B, 0x3A, 0x2C, 255), fontSize * 0.7f);
                dl->AddText(ImVec2(tagPos.x + fontSize * 0.5f, tagPos.y + fontSize * 0.2f),
                            IM_COL32(0x3F, 0xCF, 0x8E, 255), tag);
                right -= tagW + fontSize * 0.4f;
            }
            // Visionmir: profile kept outside the Visionmir folder (e.g. in the cloud)
            if (external) {
                const std::string tag = fmt::format("{} {}", ICON_MS_CLOUD, TR("fora da pasta do Visionmir"));
                const float tagW = ImGui::CalcTextSize(tag.c_str()).x + fontSize;
                const ImVec2 tagPos(right - tagW, rowPos.y + (rowHeight - fontSize * 1.4f) * 0.5f);
                ImDrawList *dl = ImGui::GetWindowDrawList();
                dl->AddRectFilled(tagPos, ImVec2(tagPos.x + tagW, tagPos.y + fontSize * 1.4f),
                                  IM_COL32(0xE6, 0xEE, 0xFB, 255), fontSize * 0.7f);
                dl->AddRect(tagPos, ImVec2(tagPos.x + tagW, tagPos.y + fontSize * 1.4f), IM_COL32(0xB9, 0xCC, 0xF2, 255),
                            fontSize * 0.7f);
                dl->AddText(ImVec2(tagPos.x + fontSize * 0.5f, tagPos.y + fontSize * 0.2f),
                            IM_COL32(0x2F, 0x5F, 0xD0, 255), tag.c_str());
            }
            // Back below the row; the Dummy tells ImGui the list really goes down to here
            ImGui::SetCursorScreenPos(after);
            ImGui::Dummy(ImVec2(0, 0));
            ImGui::PopID();
        };
        drawRow("");
        for (const auto &name : names) {
            drawRow(name);
        }
    }
    ImGui::EndChild();

    // ---- Buttons (Visionmir: selected profile on top, "Adicionar perfil" below) ------------------------------------
    const bool isPadrao = m_selected.empty();
    const ImVec4 sectionColor = kColMuted;
    ImGui::Spacing();
    ImGui::TextColored(sectionColor, "%s",
                       fmt::format(fmt::runtime(TR("PERFIL SELECIONADO: {}")),
                                   isPadrao ? std::string{TR("Padrão")} : m_selected)
                           .c_str());
    ImGui::BeginDisabled(m_selected == current);
    if (ImGui::Button(TR("Usar este perfil"))) {
        user_profiles::RequestUse(m_context, m_selected);
    }
    ImGui::EndDisabled();
    ImGui::SameLine();
    ImGui::BeginDisabled(isPadrao);
    if (ImGui::Button(TR("Renomear"))) {
        m_dialog = Dialog::Rename;
        m_openDialog = true;
        std::snprintf(m_name, sizeof(m_name), "%s", m_selected.c_str());
        m_error.clear();
    }
    ImGui::SameLine();
    if (ImGui::Button(TR("Trocar foto"))) {
        PickPhoto(true);
    }
    ImGui::SameLine();
    if (ImGui::Button(TR("Tirar foto"))) {
        std::string error;
        user_profiles::SetPhoto(m_context, m_selected, {}, error);
        m_avatars.Clear();
    }

    if (ImGui::Button(fmt::format("{} {}", ICON_MS_CLOUD, TR("Mover perfil...")).c_str())) {
        m_dialog = Dialog::Move;
        m_openDialog = true;
        m_error.clear();
        m_moveDestParent.clear();
        user_profiles::FolderStats(m_context, m_selected, m_moveBytes, m_moveSaveStates);
    }
    ImGui::SetItemTooltip("%s", TR("Leva o perfil para outra pasta, por exemplo do Google Drive, para usá-lo em "
                                   "mais de um PC."));
    ImGui::SameLine();
    if (ImGui::Button(fmt::format("{} {}", ICON_MS_UPLOAD, TR("Exportar perfil...")).c_str())) {
        m_dialog = Dialog::Export;
        m_openDialog = true;
        m_error.clear();
        m_exportStates = true;
        user_profiles::FolderStats(m_context, m_selected, m_moveBytes, m_moveSaveStates);
        m_exportStatesBytes = 0;
        {
            std::error_code ec{};
            const auto states = m_context.profile.GetUserProfileFolder(m_selected) / "States";
            for (auto it = std::filesystem::recursive_directory_iterator(states, ec);
                 !ec && it != std::filesystem::recursive_directory_iterator(); it.increment(ec)) {
                if (it->is_regular_file(ec)) {
                    m_exportStatesBytes += it->file_size(ec);
                }
            }
        }
    }
    ImGui::SetItemTooltip("%s", TR("Cria um arquivo .zip com o perfil, para backup ou para levar a outro PC."));
    {
        const char *removeLabel = TR("Apagar");
        const float w = ImGui::CalcTextSize(removeLabel).x + style.FramePadding.x * 2.0f;
        ImGui::SameLine(std::max(ImGui::GetCursorPosX() + style.ItemSpacing.x,
                                 ImGui::GetWindowContentRegionMax().x - w));
        ImGui::PushStyleColor(ImGuiCol_Text, kColDanger);
        if (ImGui::Button(removeLabel)) {
            m_dialog = Dialog::Remove;
            m_openDialog = true;
            m_error.clear();
        }
        ImGui::PopStyleColor();
    }
    ImGui::EndDisabled();

    ImGui::Spacing();
    ImGui::Separator();
    ImGui::TextColored(sectionColor, "%s", TR("ADICIONAR PERFIL"));
    ImGui::PushStyleColor(ImGuiCol_Button, kColAccent);
    ImGui::PushStyleColor(ImGuiCol_ButtonHovered, kColAccentHover);
    if (ImGui::Button(fmt::format("{} {}", ICON_MS_ADD, TR("Novo perfil")).c_str())) {
        m_dialog = Dialog::Create;
        m_openDialog = true;
        m_name[0] = '\0';
        m_photo.clear();
        m_error.clear();
    }
    ImGui::PopStyleColor(2);
    ImGui::SameLine();
    if (ImGui::Button(fmt::format("{} {}", ICON_MS_DOWNLOAD, TR("Importar perfil...")).c_str())) {
        PickImportFile();
    }
    ImGui::SetItemTooltip("%s", TR("Adiciona um perfil a partir de um .zip exportado pelo Visionmir."));
    ImGui::SameLine();
    if (ImGui::Button(fmt::format("{} {}", ICON_MS_FOLDER_OPEN, TR("Abrir perfil de uma pasta...")).c_str())) {
        PickFolder(FolderPurpose::OpenProfile);
    }
    ImGui::SetItemTooltip("%s", TR("Para usar um perfil que está numa pasta da nuvem (Google Drive, OneDrive, "
                                   "Dropbox), por exemplo um perfil movido em outro PC."));

    ImGui::PushTextWrapPos(0.0f);
    ImGui::TextColored(kColMuted, "%s",
                       TR("O perfil Padrão não pode ser apagado, renomeado, movido nem exportado. Trocar de perfil "
                          "fecha o jogo aberto. Clique duplo num perfil para usá-lo."));
    if (!m_error.empty() && m_dialog == Dialog::None) {
        ImGui::TextColored(kColDanger, "%s", TR(m_error.c_str()));
    }
    if (!m_notice.empty() && m_dialog == Dialog::None) {
        ImGui::TextColored(ImVec4(0.25f, 0.81f, 0.56f, 1.0f), "%s", m_notice.c_str());
    }
    ImGui::PopTextWrapPos();

    DrawDialog();
}

void ProfilesSettingsView::DrawDialog() {
    const float fontSize = ImGui::GetFontSize();
    if (m_openDialog) {
        ImGui::OpenPopup("##perfil_dialogo");
        m_openDialog = false;
    }
    ImGui::SetNextWindowPos(ImGui::GetMainViewport()->GetCenter(), ImGuiCond_Appearing, ImVec2(0.5f, 0.5f));
    ImGui::SetNextWindowSize(ImVec2(fontSize * 28.0f, 0));
    if (!ImGui::BeginPopupModal("##perfil_dialogo", nullptr,
                                ImGuiWindowFlags_NoTitleBar | ImGuiWindowFlags_NoResize | ImGuiWindowFlags_NoMove |
                                    ImGuiWindowFlags_NoSavedSettings | ImGuiWindowFlags_AlwaysAutoResize)) {
        return;
    }
    const YmirImGuiData *imguiData = GetYmirImGuiData();
    auto close = [&] {
        m_dialog = Dialog::None;
        ImGui::CloseCurrentPopup();
    };

    if (m_dialog == Dialog::Move) {
        DrawMoveDialog();
        ImGui::EndPopup();
        return;
    }
    if (m_dialog == Dialog::Export) {
        DrawExportDialog();
        ImGui::EndPopup();
        return;
    }
    if (m_dialog == Dialog::Import) {
        DrawImportDialog();
        ImGui::EndPopup();
        return;
    }

    if (m_dialog == Dialog::Remove) {
        ImGui::PushFont(imguiData->fonts.sansSerif.bold, imguiData->fontSizes.large);
        ImGui::TextUnformatted(TR("Apagar perfil"));
        ImGui::PopFont();
        ImGui::Spacing();
        ImGui::PushTextWrapPos(fontSize * 26.0f);
        ImGui::Text(TR("Apagar o perfil \"%s\"? Todos os saves dele (memória interna, cartucho e estados salvos) "
                       "serão apagados e não poderão ser recuperados."),
                    m_selected.c_str());
        if (user_profiles::IsExternal(m_context, m_selected)) {
            ImGui::TextColored(kColDanger, "%s",
                               TR("Este perfil está fora da pasta do Visionmir: os arquivos também serão apagados de "
                                  "lá (e da nuvem, se for uma pasta sincronizada)."));
        }
        ImGui::PopTextWrapPos();
        ImGui::Spacing();
        const float bw = fontSize * 6.5f;
        ImGui::SetCursorPosX(ImGui::GetWindowContentRegionMax().x - bw * 2 - ImGui::GetStyle().ItemSpacing.x);
        if (ImGui::Button(TR("Cancelar"), ImVec2(bw, 0))) {
            close();
        }
        ImGui::SameLine();
        ImGui::PushStyleColor(ImGuiCol_Button, ImVec4(0.76f, 0.15f, 0.15f, 1.0f));
        ImGui::PushStyleColor(ImGuiCol_ButtonHovered, ImVec4(0.88f, 0.22f, 0.22f, 1.0f));
        if (ImGui::Button(TR("Apagar"), ImVec2(bw, 0))) {
            std::string error;
            if (!user_profiles::Remove(m_context, m_selected, error)) {
                m_error = error;
            }
            m_selected = m_context.profile.GetUserProfile();
            m_avatars.Clear();
            close();
        }
        ImGui::PopStyleColor(2);
        ImGui::EndPopup();
        return;
    }

    const bool creating = m_dialog == Dialog::Create;
    ImGui::PushFont(imguiData->fonts.sansSerif.bold, imguiData->fontSizes.large);
    ImGui::TextUnformatted(creating ? TR("Novo perfil") : TR("Renomear perfil"));
    ImGui::PopFont();
    ImGui::Spacing();

    const std::string typed = Trim(m_name);
    if (creating) {
        // Photo on the left
        ImGui::BeginGroup();
        const float big = std::floor(fontSize * 5.5f);
        if (m_photo.empty()) {
            m_avatars.DrawFile({}, typed, big, true);
        } else {
            m_avatars.DrawFile(m_photo, typed, big, true);
        }
        if (ImGui::Button(TR("Escolher foto..."), ImVec2(big, 0))) {
            PickPhoto(false);
        }
        ImGui::TextDisabled("%s", TR("PNG ou JPG · opcional"));
        ImGui::EndGroup();
        ImGui::SameLine(0.0f, fontSize);
    }

    ImGui::BeginGroup();
    ImGui::TextUnformatted(TR("Nome"));
    ImGui::SetNextItemWidth(fontSize * 14.0f);
    if (ImGui::IsWindowAppearing()) {
        ImGui::SetKeyboardFocusHere();
    }
    const bool enter = ImGui::InputText("##nome", m_name, sizeof(m_name),
                                        ImGuiInputTextFlags_CallbackCharFilter | ImGuiInputTextFlags_EnterReturnsTrue,
                                        LimitNameCallback, m_name);
    ImGui::TextDisabled("%s", TR("Até 12 caracteres"));
    ImGui::SameLine();
    ImGui::TextDisabled("%zu/%zu", user_profiles::CountChars(m_name), user_profiles::kMaxNameLength);
    if (creating) {
        ImGui::PushTextWrapPos(ImGui::GetCursorPosX() + fontSize * 14.0f);
        ImGui::TextDisabled(TR("Os saves deste perfil ficam em Save\\Profiles\\%s\\. Sem foto, aparece a inicial do "
                               "nome."),
                            typed.empty() ? "..." : typed.c_str());
        ImGui::PopTextWrapPos();
    }
    ImGui::EndGroup();

    const char *problem = nullptr;
    const bool valid = user_profiles::CheckName(m_context, typed, problem, creating ? std::string_view{} : m_selected);
    if (!typed.empty() && !valid && problem != nullptr) {
        ImGui::TextColored(kColDanger, "%s", TR(problem));
    }
    if (!m_error.empty()) {
        ImGui::TextColored(kColDanger, "%s", TR(m_error.c_str()));
    }

    ImGui::Spacing();
    const float bw = fontSize * 7.0f;
    ImGui::SetCursorPosX(ImGui::GetWindowContentRegionMax().x - bw * 2 - ImGui::GetStyle().ItemSpacing.x);
    if (ImGui::Button(TR("Cancelar"), ImVec2(bw, 0)) || ImGui::IsKeyPressed(ImGuiKey_Escape)) {
        close();
    }
    ImGui::SameLine();
    ImGui::BeginDisabled(!valid);
    ImGui::PushStyleColor(ImGuiCol_Button, kColAccent);
    ImGui::PushStyleColor(ImGuiCol_ButtonHovered, kColAccentHover);
    if (ImGui::Button(creating ? TR("Criar perfil") : TR("Renomear"), ImVec2(bw, 0)) || (enter && valid)) {
        std::string error;
        const bool ok = creating ? user_profiles::Create(m_context, typed, m_photo, error)
                                 : user_profiles::Rename(m_context, m_selected, typed, error);
        if (ok) {
            m_selected = typed;
            m_avatars.Clear();
            close();
        } else {
            m_error = error;
        }
    }
    ImGui::PopStyleColor(2);
    ImGui::EndDisabled();
    ImGui::EndPopup();
}

// Visionmir: "Mover perfil" (to a cloud folder, or back to the Visionmir folder)
void ProfilesSettingsView::DrawMoveDialog() {
    const YmirImGuiData *imguiData = GetYmirImGuiData();
    const float fontSize = ImGui::GetFontSize();
    const float wrapW = fontSize * 26.0f;
    auto close = [&] {
        m_dialog = Dialog::None;
        ImGui::CloseCurrentPopup();
    };
    const bool external = user_profiles::IsExternal(m_context, m_selected);

    ImGui::PushFont(imguiData->fonts.sansSerif.bold, imguiData->fontSizes.large);
    ImGui::TextUnformatted(fmt::format(fmt::runtime(TR("Mover perfil \"{}\"")), m_selected).c_str());
    ImGui::PopFont();
    ImGui::Spacing();
    ImGui::PushTextWrapPos(ImGui::GetCursorPosX() + wrapW);
    ImGui::TextColored(kColMuted, "%s",
                       TR("Escolha uma pasta do Google Drive, OneDrive ou Dropbox para usar este perfil em mais de um "
                          "PC. Saves, save states, cheats, configurações de jogo e a foto vão juntos."));
    ImGui::PopTextWrapPos();
    ImGui::Spacing();

    const float col = fontSize * 6.0f;
    ImGui::AlignTextToFramePadding();
    ImGui::TextColored(kColMuted, "%s", TR("Agora em"));
    ImGui::SameLine(col);
    ImGui::TextUnformatted(external ? ToUTF8(m_context.profile.GetUserProfileFolder(m_selected).make_preferred()).c_str()
                                    : fmt::format("Save\\Profiles\\{}\\", m_selected).c_str());

    ImGui::AlignTextToFramePadding();
    ImGui::TextColored(kColMuted, "%s", TR("Mover para"));
    ImGui::SameLine(col);
    {
        const std::string dest =
            m_moveDestParent.empty()
                ? std::string{TR("(escolha uma pasta)")}
                : ToUTF8((m_moveDestParent / std::filesystem::path{std::u8string{m_selected.begin(), m_selected.end()}})
                             .make_preferred());
        const char *pickLabel = TR("Escolher pasta...");
        const float pickW = ImGui::CalcTextSize(pickLabel).x + ImGui::GetStyle().FramePadding.x * 2.0f;
        const float boxW = wrapW - col - pickW - ImGui::GetStyle().ItemSpacing.x;
        ImGui::PushStyleColor(ImGuiCol_Text, m_moveDestParent.empty() ? kColMuted : kColAccent);
        ImGui::SetNextItemWidth(boxW);
        std::string shown = dest;
        ImGui::InputText("##dest", shown.data(), shown.size() + 1, ImGuiInputTextFlags_ReadOnly);
        ImGui::PopStyleColor();
        ImGui::SameLine();
        if (ImGui::Button(pickLabel)) {
            PickFolder(FolderPurpose::MoveDestination);
        }
    }

    ImGui::TextColored(kColMuted, "%s", TR("Tamanho"));
    ImGui::SameLine(col);
    ImGui::TextUnformatted(fmt::format(fmt::runtime(TR("{:.0f} MB ({} save states)")),
                                       static_cast<double>(m_moveBytes) / (1024.0 * 1024.0), m_moveSaveStates)
                               .c_str());
    ImGui::Spacing();

    ImGui::PushTextWrapPos(ImGui::GetCursorPosX() + wrapW);
    ImGui::TextColored(ImVec4(0.85f, 0.62f, 0.10f, 1.0f), "%s",
                       TR("Não jogue com este perfil em dois PCs ao mesmo tempo: um save pode apagar o outro."));
    if (!m_error.empty()) {
        ImGui::TextColored(kColDanger, "%s", m_error.c_str());
    }
    ImGui::PopTextWrapPos();
    ImGui::Spacing();

    if (external) {
        ImGui::AlignTextToFramePadding();
        if (ImGui::TextLink(TR("Voltar para a pasta do Visionmir"))) {
            std::string error;
            if (user_profiles::MoveBack(m_context, m_selected, error)) {
                m_avatars.Clear();
                close();
                return;
            }
            m_error = error;
        }
        ImGui::SameLine();
    }
    const float bw = fontSize * 6.5f;
    ImGui::SetCursorPosX(std::max(ImGui::GetCursorPosX(),
                                  ImGui::GetWindowContentRegionMax().x - bw * 2 - ImGui::GetStyle().ItemSpacing.x));
    if (ImGui::Button(TR("Cancelar"), ImVec2(bw, 0)) || ImGui::IsKeyPressed(ImGuiKey_Escape)) {
        close();
        return;
    }
    ImGui::SameLine();
    ImGui::BeginDisabled(m_moveDestParent.empty());
    ImGui::PushStyleColor(ImGuiCol_Button, kColAccent);
    ImGui::PushStyleColor(ImGuiCol_ButtonHovered, kColAccentHover);
    if (ImGui::Button(TR("Mover"), ImVec2(bw, 0))) {
        std::string error;
        if (user_profiles::Move(m_context, m_selected, m_moveDestParent, error)) {
            m_avatars.Clear();
            close();
        } else {
            m_error = error;
        }
    }
    ImGui::PopStyleColor(2);
    ImGui::EndDisabled();
}

// Visionmir: "Exportar perfil"
void ProfilesSettingsView::DrawExportDialog() {
    const YmirImGuiData *imguiData = GetYmirImGuiData();
    const float fontSize = ImGui::GetFontSize();
    const float wrapW = fontSize * 24.0f;
    auto close = [&] {
        m_dialog = Dialog::None;
        ImGui::CloseCurrentPopup();
    };
    auto mb = [](uintmax_t bytes) { return static_cast<double>(bytes) / (1024.0 * 1024.0); };

    ImGui::PushFont(imguiData->fonts.sansSerif.bold, imguiData->fontSizes.large);
    ImGui::TextUnformatted(fmt::format(fmt::runtime(TR("Exportar perfil \"{}\"")), m_selected).c_str());
    ImGui::PopFont();
    ImGui::Spacing();
    ImGui::PushTextWrapPos(ImGui::GetCursorPosX() + wrapW);
    ImGui::TextColored(kColMuted, "%s",
                       TR("Cria um arquivo .zip com o perfil, para guardar de backup ou levar para outro PC "
                          "(pendrive, e-mail...)."));
    ImGui::PopTextWrapPos();
    ImGui::Spacing();
    const float col = fontSize * 6.5f;
    ImGui::TextColored(kColMuted, "%s", TR("Vai junto"));
    ImGui::SameLine(col);
    ImGui::TextUnformatted(TR("saves, cheats, config. dos jogos e foto"));
    ImGui::TextColored(kColMuted, "%s", TR("Tamanho"));
    ImGui::SameLine(col);
    const uintmax_t withoutStates = m_moveBytes >= m_exportStatesBytes ? m_moveBytes - m_exportStatesBytes : 0;
    ImGui::TextUnformatted(
        fmt::format("{:.0f} MB", mb(m_exportStates ? m_moveBytes : withoutStates)).c_str());
    ImGui::Checkbox(fmt::format(fmt::runtime(TR("Incluir save states ({} · +{:.0f} MB)")), m_moveSaveStates,
                                mb(m_exportStatesBytes))
                        .c_str(),
                    &m_exportStates);
    ImGui::TextDisabled("%s", fmt::format(fmt::runtime(TR("Arquivo: {} - perfil Visionmir.zip")), m_selected).c_str());
    ImGui::Spacing();

    const float bw = fontSize * 6.5f;
    ImGui::SetCursorPosX(ImGui::GetWindowContentRegionMax().x - bw * 2 - ImGui::GetStyle().ItemSpacing.x);
    if (ImGui::Button(TR("Cancelar"), ImVec2(bw, 0)) || ImGui::IsKeyPressed(ImGuiKey_Escape)) {
        close();
        return;
    }
    ImGui::SameLine();
    ImGui::PushStyleColor(ImGuiCol_Button, kColAccent);
    ImGui::PushStyleColor(ImGuiCol_ButtonHovered, kColAccentHover);
    if (ImGui::Button(TR("Exportar..."), ImVec2(bw, 0))) {
        PickExportFile();
        close();
    }
    ImGui::PopStyleColor(2);
}

// Visionmir: "Importar perfil"
void ProfilesSettingsView::DrawImportDialog() {
    const YmirImGuiData *imguiData = GetYmirImGuiData();
    const float fontSize = ImGui::GetFontSize();
    auto close = [&] {
        m_dialog = Dialog::None;
        ImGui::CloseCurrentPopup();
    };

    ImGui::PushFont(imguiData->fonts.sansSerif.bold, imguiData->fontSizes.large);
    ImGui::TextUnformatted(TR("Importar perfil"));
    ImGui::PopFont();
    ImGui::Spacing();

    const std::string typed = Trim(m_name);
    const float avatar = std::floor(fontSize * 3.0f);
    m_avatars.DrawFile(m_importPhoto, typed, avatar);
    ImGui::SameLine(0.0f, fontSize * 0.8f);
    ImGui::BeginGroup();
    ImGui::Dummy(ImVec2(0.0f, (avatar - fontSize * 2.4f) * 0.5f));
    ImGui::PushFont(imguiData->fonts.sansSerif.bold, 0.0f);
    ImGui::TextUnformatted(ToUTF8(m_importZip.filename()).c_str());
    ImGui::PopFont();
    ImGui::TextColored(kColMuted, "%s",
                       fmt::format(fmt::runtime(TR("{} save states · {:.0f} MB")), m_importInfo.saveStates,
                                   static_cast<double>(m_importInfo.bytes) / (1024.0 * 1024.0))
                           .c_str());
    ImGui::EndGroup();
    ImGui::Spacing();

    ImGui::TextUnformatted(TR("Nome do perfil"));
    ImGui::SetNextItemWidth(fontSize * 14.0f);
    const bool enter = ImGui::InputText("##import_name", m_name, sizeof(m_name),
                                        ImGuiInputTextFlags_CallbackCharFilter | ImGuiInputTextFlags_EnterReturnsTrue,
                                        LimitNameCallback, m_name);
    const char *problem = nullptr;
    const bool valid = user_profiles::CheckName(m_context, typed, problem);
    if (!valid && problem != nullptr) {
        ImGui::PushTextWrapPos(ImGui::GetCursorPosX() + fontSize * 24.0f);
        if (std::strcmp(problem, TR("Já existe um perfil com esse nome.")) == 0) {
            ImGui::TextColored(kColDanger, "%s",
                               fmt::format(fmt::runtime(TR("Já existe um perfil com esse nome. Digite outro (ex.: {} 2).")),
                                           typed)
                                   .c_str());
        } else {
            ImGui::TextColored(kColDanger, "%s", TR(problem));
        }
        ImGui::PopTextWrapPos();
    }
    if (!m_error.empty()) {
        ImGui::TextColored(kColDanger, "%s", m_error.c_str());
    }
    ImGui::Spacing();

    const float bw = fontSize * 6.5f;
    ImGui::SetCursorPosX(ImGui::GetWindowContentRegionMax().x - bw * 2 - ImGui::GetStyle().ItemSpacing.x);
    if (ImGui::Button(TR("Cancelar"), ImVec2(bw, 0)) || ImGui::IsKeyPressed(ImGuiKey_Escape)) {
        close();
        return;
    }
    ImGui::SameLine();
    ImGui::BeginDisabled(!valid);
    ImGui::PushStyleColor(ImGuiCol_Button, kColAccent);
    ImGui::PushStyleColor(ImGuiCol_ButtonHovered, kColAccentHover);
    if (ImGui::Button(TR("Importar"), ImVec2(bw, 0)) || (enter && valid)) {
        std::string error;
        if (user_profiles::Import(m_context, m_importZip, typed, error)) {
            m_selected = typed;
            m_notice = fmt::format(fmt::runtime(TR("Perfil \"{}\" importado.")), typed);
            m_error.clear();
            m_avatars.Clear();
            close();
        } else {
            m_error = error;
        }
    }
    ImGui::PopStyleColor(2);
    ImGui::EndDisabled();
}

} // namespace app::ui
