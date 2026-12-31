#include "profile.hpp"

#include <ymir/util/process.hpp>

#include <SDL3/SDL_filesystem.h>

#include <string>

namespace app {

// Must match the order listed in the ProfilePath enum.
const std::filesystem::path kPathSuffixes[] = {
    "",                                           // Root
    "BIOS",                                       // IPLROMImages
    std::filesystem::path("roms") / "cdb",        // CDBlockROMImages
    std::filesystem::path("roms") / "cart",       // ROMCartImages
    "Save",                                       // BackupMemory
    std::filesystem::path("Save") / "Exported",   // ExportedBackups
    std::filesystem::path("System") / "State",    // PersistentState
    std::filesystem::path("Save") / "States",     // SaveStates
    std::filesystem::path("System") / "Dumps",    // Dumps
    "Screenshots",                                // Screenshots
    std::filesystem::path("Save") / "Internal",   // InternalBackups
    std::filesystem::path("Save") / "Cartridge",  // CartridgeBackups
    "Covers",                                     // Covers
};

Profile::Profile() {
    UsePortableProfilePath();
}

std::filesystem::path Profile::GetUserProfilePath() {
    char *cpath = SDL_GetPrefPath(Ymir_ORGANIZATION_NAME, Ymir_APP_NAME);
    std::string path = cpath;
    SDL_free(cpath);
    return std::u8string{path.begin(), path.end()};
}

std::filesystem::path Profile::GetPortableProfilePath() {
#ifdef __APPLE__
    // SDL_GetCurrentDirectory() returns "/" for some reason
    return GetExecutableProfilePath();
#else
    char *cpath = SDL_GetCurrentDirectory();
    std::string path = cpath;
    SDL_free(cpath);
    return std::u8string{path.begin(), path.end()};
#endif
}

std::filesystem::path Profile::GetExecutableProfilePath() {
    return util::GetCurrentProcessExecutablePath().parent_path();
}

void Profile::UseUserProfilePath() {
    m_profilePath = GetUserProfilePath();
}

void Profile::UsePortableProfilePath() {
    m_profilePath = GetPortableProfilePath();
}

void Profile::UseExecutableProfilePath() {
    m_profilePath = GetExecutableProfilePath();
}

void Profile::UseProfilePath(std::filesystem::path path) {
    m_profilePath = path;
}

bool Profile::CheckFolders() const {
    for (size_t i = 0; i < static_cast<size_t>(ProfilePath::_Count); ++i) {
        const auto path = GetPath(static_cast<ProfilePath>(i));
        if (!std::filesystem::is_directory(path)) {
            return false;
        }
    }
    return true;
}

bool Profile::CreateFolders(std::error_code &error) {
    error.clear();

    for (size_t i = 0; i < static_cast<size_t>(ProfilePath::_Count); ++i) {
        const auto path = GetPath(static_cast<ProfilePath>(i));
        if (!std::filesystem::is_directory(path)) {
            std::filesystem::create_directories(path, error);
        }

        if (error) {
            return false;
        }
    }
    return true;
}

std::filesystem::path Profile::GetPath(ProfilePath profPath) const {
    const auto index = static_cast<size_t>(profPath);
    if (index < std::size(kPathSuffixes)) {
        if (!m_pathOverrides[index].empty()) {
            return m_pathOverrides[index];
        }
        if (!m_userProfile.empty() && IsSavePath(profPath)) {
            // The profile's folder takes the place of Save/: Save/Internal -> Save/Profiles/<name>/Internal
            return GetUserProfileFolder(m_userProfile) / kPathSuffixes[index].lexically_relative("Save") / "";
        }
        return m_profilePath / kPathSuffixes[index] / "";
    } else {
        return m_profilePath / "";
    }
}

std::filesystem::path Profile::GetPathOverride(ProfilePath profPath) const {
    const auto index = static_cast<size_t>(profPath);
    return m_pathOverrides[index];
}

void Profile::SetPathOverride(ProfilePath profPath, std::filesystem::path path) {
    const auto index = static_cast<size_t>(profPath);
    m_pathOverrides[index] = path;
}

void Profile::ClearOverridePath(ProfilePath profPath) {
    const auto index = static_cast<size_t>(profPath);
    m_pathOverrides[index].clear();
}

} // namespace app

namespace app {

void Profile::SetUserProfile(std::string name) {
    m_userProfile = std::move(name);
}

void Profile::SetExternalFolder(const std::string &name, const std::filesystem::path &folder) {
    if (folder.empty()) {
        m_externalFolders.erase(name);
    } else {
        m_externalFolders[name] = folder;
    }
}

std::filesystem::path Profile::GetExternalFolder(const std::string &name) const {
    if (auto it = m_externalFolders.find(name); it != m_externalFolders.end()) {
        return it->second;
    }
    return {};
}

std::filesystem::path Profile::GetUserProfileFolder(const std::string &name) const {
    if (auto it = m_externalFolders.find(name); it != m_externalFolders.end()) {
        return it->second;
    }
    return m_profilePath / "Save" / "Profiles" / std::filesystem::path{std::u8string{name.begin(), name.end()}};
}

bool Profile::IsSavePath(ProfilePath profPath) {
    switch (profPath) {
    case ProfilePath::BackupMemory:
    case ProfilePath::ExportedBackups:
    case ProfilePath::SaveStates:
    case ProfilePath::InternalBackups:
    case ProfilePath::CartridgeBackups: return true;
    default: return false;
    }
}

} // namespace app
