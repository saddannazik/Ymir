#pragma once

// Visionmir: files kept per game (cheats, game settings). They're named "<game file name> [<disc code>].txt", and
// found by the disc code when the game file has another name (e.g. on another PC), like the save states.

#include <filesystem>
#include <string>

namespace app::game_files {

// Disc code of a game ("MK-81803", "T-1214G-D2" for disc 2 of a set), read from the disc (cached). Empty if unknown.
std::string DiscCode(const std::filesystem::path &discPath);

// The game's file in the folder: the one with its current name, or the one with the same disc code (then renamed to
// the current name). If there's none, the path where it should be created.
// knownCode: the disc code if the caller already has it (skips reading the disc).
std::filesystem::path Find(const std::filesystem::path &folder, const std::filesystem::path &discPath,
                           const std::string &extension = ".txt", const std::string &knownCode = {});

} // namespace app::game_files
