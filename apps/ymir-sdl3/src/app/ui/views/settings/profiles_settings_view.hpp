#pragma once

#include "settings_view_base.hpp"

#include <app/ui/widgets/avatar_widgets.hpp>

#include <filesystem>
#include <mutex>
#include <string>

namespace app::ui {

// Visionmir: user profiles (Configurações > Perfis)
class ProfilesSettingsView : public SettingsViewBase {
public:
    ProfilesSettingsView(SharedContext &context);

    void Display();

private:
    widgets::AvatarCache m_avatars;

    std::string m_selected; // profile selected in the list ("" = Padrão)
    bool m_selectedValid = false;

    // "Novo perfil" / "Renomear" dialog
    enum class Dialog { None, Create, Rename, Remove, Move };
    Dialog m_dialog = Dialog::None;
    bool m_openDialog = false;
    char m_name[64] = {};
    std::filesystem::path m_photo;
    std::string m_error;

    // Photo picked in the file dialog (it may answer from another thread)
    std::mutex m_pickMutex;
    std::filesystem::path m_pickedPhoto;
    bool m_pickedForSelected = false; // true: "Trocar foto" of the selected profile; false: photo of the new profile
    bool m_hasPick = false;

    void PickPhoto(bool forSelected);
    static void OnPhotoPicked(void *userdata, std::filesystem::path file, int filter);
    static void OnPhotoPickError(void *userdata, const char *message, int filter);

    void DrawDialog();
    void DrawMoveDialog();

    // Visionmir: folder picked for "Mover perfil" (destination) or "Abrir perfil de uma pasta"
    enum class FolderPurpose { MoveDestination, OpenProfile };
    FolderPurpose m_folderPurpose = FolderPurpose::MoveDestination;
    std::filesystem::path m_pickedFolder;
    bool m_hasFolderPick = false;
    std::filesystem::path m_moveDestParent;
    uintmax_t m_moveBytes = 0;
    int m_moveSaveStates = 0;
    void PickFolder(FolderPurpose purpose);
    static void OnFolderPicked(void *userdata, std::filesystem::path folder, int filter);
};

} // namespace app::ui
