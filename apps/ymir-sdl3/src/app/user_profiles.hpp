#pragma once

// Visionmir: user profiles, like in the Eden emulator. Without any, the "Padrão" profile is used (the normal Save/
// folder, no name, no photo). Each profile created has a name (up to 12 characters), an optional photo and its own
// saves in <profile>/Save/Profiles/<name>/ (internal memory, cartridge, save states, exported saves). Settings and
// controls are shared by all profiles.

#include <cstdint>
#include <filesystem>
#include <string>
#include <string_view>
#include <vector>

namespace app {

struct SharedContext;

namespace user_profiles {

    inline constexpr size_t kMaxNameLength = 12; // characters

    // Names of the profiles created, in alphabetical order (without "Padrão")
    std::vector<std::string> List(SharedContext &ctx);

    // The profile's photo, or an empty path if it has none
    std::filesystem::path PhotoPath(SharedContext &ctx, const std::string &name);

    // Number of characters (not bytes) of a UTF-8 text
    size_t CountChars(std::string_view text);

    // Checks a name for a new profile; on failure, error holds the reason (Portuguese, goes through TR)
    bool CheckName(SharedContext &ctx, std::string_view name, const char *&error, std::string_view ignore = {});

    bool Create(SharedContext &ctx, const std::string &name, const std::filesystem::path &photo, std::string &error);
    bool Rename(SharedContext &ctx, const std::string &from, const std::string &to, std::string &error);
    bool SetPhoto(SharedContext &ctx, const std::string &name, const std::filesystem::path &photo, std::string &error);
    bool Remove(SharedContext &ctx, const std::string &name, std::string &error);

    // Starts using a profile's saves ("" = Padrão). Closes the game that is open.
    void Use(SharedContext &ctx, const std::string &name);

    // On startup: picks the profile saved in the settings (falls back to Padrão if it no longer exists)
    void ApplyFromSettings(SharedContext &ctx);

    // ---- Visionmir: profiles outside the Visionmir folder (e.g. in a Google Drive/OneDrive/Dropbox folder) ----

    // Reads where the moved profiles are (System/State/profile-locations.txt; each PC has its own)
    void LoadLocations(SharedContext &ctx);

    // Whether a profile was moved out of Save/Profiles
    bool IsExternal(SharedContext &ctx, const std::string &name);

    // Total size in bytes and number of save states of a profile's folder
    void FolderStats(SharedContext &ctx, const std::string &name, uintmax_t &bytes, int &saveStates);

    // Moves a profile's folder to <destParent>/<name> (and starts using it from there)
    bool Move(SharedContext &ctx, const std::string &name, const std::filesystem::path &destParent, std::string &error);

    // Moves a profile back to Save/Profiles/<name>
    bool MoveBack(SharedContext &ctx, const std::string &name, std::string &error);

    // Adds a profile that is in another folder (e.g. moved there on another PC). name gets the profile's name.
    bool OpenFromFolder(SharedContext &ctx, const std::filesystem::path &folder, std::string &name, std::string &error);

    // Exportar/Importar perfil (.zip)
    bool Export(SharedContext &ctx, const std::string &name, const std::filesystem::path &zipPath, bool includeStates,
                std::string &error);
    bool Import(SharedContext &ctx, const std::filesystem::path &zipPath, const std::string &name, std::string &error);

    // "Em uso" mark: while a profile is used, its folder has a small file with the PC's name and the time
    struct LockInfo {
        std::string pc;
        std::string since;
    };
    // Whether the profile seems to be open on another PC
    bool OtherPCLock(SharedContext &ctx, const std::string &name, LockInfo &info);
    // Uses the profile, or asks first (Perfil aberto em outro PC) if it seems to be open on another PC
    void RequestUse(SharedContext &ctx, const std::string &name);
    // Removes the mark of the profile in use (when Visionmir closes)
    void ReleaseLock(SharedContext &ctx);

} // namespace user_profiles

} // namespace app
