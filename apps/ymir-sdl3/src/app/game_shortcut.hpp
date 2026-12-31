#pragma once

#include <filesystem>
#include <string>

namespace app {

#ifdef _WIN32
// Visionmir: creates a shortcut on the desktop that opens the emulator with the game ("-d <game>").
// On failure, error says why. iconPath: the shortcut's icon (empty = the Visionmir icon).
bool CreateGameShortcut(const std::filesystem::path &gamePath, const std::string &title, std::string &error,
                        const std::filesystem::path &iconPath = {});

// Visionmir: opens a folder in Windows Explorer (works with spaces, brackets and accents in the name).
bool OpenFolderInExplorer(const std::filesystem::path &folder);
#endif

} // namespace app
