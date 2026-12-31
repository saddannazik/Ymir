#pragma once

#include <array>
#include <filesystem>
#include <map>
#include <string>

namespace app {

enum class ProfilePath {
    Root,             // Root of the profile    <profile>/
    IPLROMImages,     // IPL ROM images         <profile>/roms/ipl/
    CDBlockROMImages, // CD block ROM images    <profile>/roms/cdb/
    ROMCartImages,    // Cartridge ROMs         <profile>/roms/cart/
    BackupMemory,     // Saves (base folder)    <profile>/Save/
    ExportedBackups,  // Exported backup files  <profile>/Save/Exported/
    PersistentState,  // Persistent app state   <profile>/state/
    SaveStates,       // Save states            <profile>/Save/States/
    Dumps,            // Memory dumps           <profile>/dumps/
    Screenshots,      // Screenshots            <profile>/screenshots/
    InternalBackups,  // Saturn internal memory <profile>/Save/Internal/   (per game in Games/)
    CartridgeBackups, // Backup RAM cartridge   <profile>/Save/Cartridge/  (per game in Games/)
    Covers,           // Game covers            <profile>/Covers/

    _Count,
};

class Profile {
public:
    // Creates the folder manager pointing to the current working directory.
    Profile();

    // Retrieves the OS's standard user profile path.
    static std::filesystem::path GetUserProfilePath();

    // Retrieves the current working directory (aka "portable profile path").
    static std::filesystem::path GetPortableProfilePath();

    // Retrieves the directory where the executable is located at (aka "executable profile path").
    static std::filesystem::path GetExecutableProfilePath();

    // Uses the OS's standard user profile path.
    void UseUserProfilePath();

    // Uses the current working directory as the profile path.
    void UsePortableProfilePath();

    // Uses the executable directory as the profile path.
    void UseExecutableProfilePath();

    // Uses the specified profile path.
    void UseProfilePath(std::filesystem::path path);

    // Checks if the standard folders are present in the current profile path.
    bool CheckFolders() const;

    // Creates all standard folders under the given profile path.
    // Returns true if all folders were created successfully.
    bool CreateFolders(std::error_code &error);

    // Gets the specified path relative to the profile path.
    std::filesystem::path GetPath(ProfilePath profPath) const;

    // Gets the specified path override.
    std::filesystem::path GetPathOverride(ProfilePath profPath) const;

    // Overrides the specified path.
    void SetPathOverride(ProfilePath profPath, std::filesystem::path path);

    // Clears the override for the specified path.
    void ClearOverridePath(ProfilePath profPath);

    // Visionmir: user profile whose saves are used (empty = "Padrão", the normal Save/ folder). The save folders
    // (Save/ and everything in it) then point to <profile>/Save/Profiles/<name>/.
    void SetUserProfile(std::string name);
    const std::string &GetUserProfile() const {
        return m_userProfile;
    }

    // Folder of a user profile: <profile>/Save/Profiles/<name>/, or the folder it was moved to (e.g. in the cloud)
    std::filesystem::path GetUserProfileFolder(const std::string &name) const;

    // Visionmir: profiles kept outside the Visionmir folder (name -> folder); set by user_profiles
    void SetExternalFolder(const std::string &name, const std::filesystem::path &folder);
    std::filesystem::path GetExternalFolder(const std::string &name) const;
    const std::map<std::string, std::filesystem::path> &GetExternalFolders() const {
        return m_externalFolders;
    }

    // Whether a path type belongs to the saves (separate for each user profile)
    static bool IsSavePath(ProfilePath profPath);

private:
    std::filesystem::path m_profilePath;
    std::string m_userProfile;
    std::map<std::string, std::filesystem::path> m_externalFolders;

    std::array<std::filesystem::path, static_cast<size_t>(ProfilePath::_Count)> m_pathOverrides;
};

} // namespace app
