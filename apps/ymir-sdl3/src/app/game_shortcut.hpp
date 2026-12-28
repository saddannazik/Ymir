#pragma once

#include <filesystem>
#include <string>

namespace app {

#ifdef _WIN32
// Visionmir: creates a shortcut on the desktop that opens the emulator with the game ("-d <game>").
// On failure, error says why.
bool CreateGameShortcut(const std::filesystem::path &gamePath, const std::string &title, std::string &error);

// Visionmir: opens a folder in Windows Explorer (works with spaces, brackets and accents in the name).
bool OpenFolderInExplorer(const std::filesystem::path &folder);
#endif

} // namespace app
