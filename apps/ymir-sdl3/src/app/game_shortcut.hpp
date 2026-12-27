#pragma once

#include <filesystem>
#include <string>

namespace app {

#ifdef _WIN32
// Visionmir: creates a shortcut on the desktop that opens the emulator with the game ("-d <game>").
// On failure, error says why.
bool CreateGameShortcut(const std::filesystem::path &gamePath, const std::string &title, std::string &error);
#endif

} // namespace app
