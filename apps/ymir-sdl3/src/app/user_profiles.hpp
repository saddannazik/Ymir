#pragma once

// Visionmir: user profiles, like in the Eden emulator. Without any, the "Padrão" profile is used (the normal Save/
// folder, no name, no photo). Each profile created has a name (up to 12 characters), an optional photo and its own
// saves in <profile>/Save/Profiles/<name>/ (internal memory, cartridge, save states, exported saves). Settings and
// controls are shared by all profiles.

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

} // namespace user_profiles

} // namespace app
