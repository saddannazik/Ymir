#pragma once

// Visionmir: online cheat search. Downloads a public list of Saturn Action Replay codes (a Markdown file on GitHub
// Gist, by t3chnaztea, with codes from Almar's Guides), keeps a copy in Save/Cheats/ and searches it by game name.

#include <filesystem>
#include <string>
#include <string_view>
#include <vector>

namespace app::cheats::online {

inline constexpr const char *kListURL = "https://gist.githubusercontent.com/t3chnaztea/0f2ea9755ee331d2ff74227190a107d4/"
                                        "raw/sega-saturn-action-replay-codes.md";
inline constexpr const char *kCredits = "Almar's Guides (via gist de t3chnaztea)";

struct OnlineCheat {
    std::string name;
    std::string codes; // One code per line
};

struct OnlineGame {
    std::string title;  // "Rockman 8" or "Rockman 8 / Player 1 Codes"
    std::string region; // "USA", "JAPAN", "EUROPE" or empty
    std::vector<OnlineCheat> cheats;
};

struct Database {
    std::vector<OnlineGame> games;
    int codeCount = 0; // number of cheats
    std::string downloadDate;
};

/// @brief Reads the Markdown list. Games without valid codes are left out.
std::vector<OnlineGame> Parse(const std::string &markdown);

/// @brief Downloads the list (blocking; run it on another thread). Returns false and fills `error` on failure.
bool Download(std::string &out, std::string &error);

/// @brief Region of a disc from its name ("Rockman 8 (JP)" -> "JAPAN"), or empty.
std::string RegionFromName(std::string_view name);

/// @brief The name without regions, versions and other parentheses/brackets ("Rockman 8 (JP) [Rev 1]" -> "Rockman 8").
std::string CleanName(std::string_view name);

/// @brief Games that match the search, best first. The disc's region comes first among equally good matches. An
/// empty search lists every game.
std::vector<int> Search(const std::vector<OnlineGame> &games, std::string_view query, std::string_view region);

/// @brief The saved copy and its download date (Save/Cheats/online.md and online-data.txt).
bool LoadCache(const std::filesystem::path &folder, Database &db);
bool SaveCache(const std::filesystem::path &folder, const std::string &markdown, Database &db);

} // namespace app::cheats::online
