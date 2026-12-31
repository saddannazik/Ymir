#pragma once

#include <filesystem>
#include <string>

namespace app {

// Visionmir: makes a Windows icon (.ico, 256/48/32/16) from a game's cover for its desktop shortcut: the cover cut to
// a square (closer to the top on tall covers) with a small Visionmir seal in the corner. On failure, error says why.
bool MakeGameIcon(const std::filesystem::path &coverPath, const std::filesystem::path &icoPath, std::string &error);

} // namespace app
