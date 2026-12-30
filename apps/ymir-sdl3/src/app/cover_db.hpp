#pragma once

// Visionmir: online covers. The list in res/embed/covers/saturn_covers.txt links each Saturn disc code (the product
// number in the disc header, such as "T-1214G") to the name of its cover in libretro-thumbnails; the images are
// downloaded only when the user asks (Arquivo > Atualizar capas, or right click on a game > Baixar capa online).

#include <string>
#include <string_view>
#include <vector>

namespace app::covers {

/// @brief "MK-81091-50" -> "MK8109150": letters and digits only, in upper case.
std::string NormSerial(std::string_view serial);

/// @brief Cover name of a disc code, or empty when the list doesn't have it.
std::string NameForSerial(std::string_view serial);

/// @brief Covers whose names look like the search, best first (at most `max`). `region` ("JAPAN", "USA"...) comes
/// first among equally good matches.
std::vector<std::string> SearchByName(std::string_view query, std::string_view region, size_t max);

/// @brief The best cover for a game name, only if every word of the name is in it (otherwise empty).
std::string BestNameMatch(std::string_view gameName, std::string_view region);

/// @brief Region of a cover name ("Rockman 8 - Metal Heroes (Japan)" -> "JAPAN"), or empty.
std::string RegionOfCover(std::string_view coverName);

/// @brief Downloads a cover (PNG) by its name (blocking; run it on another thread).
bool Download(const std::string &coverName, std::string &data, std::string &error);

/// @brief Number of codes and of covers in the list (for the dialog).
size_t SerialCount();
size_t CoverCount();

inline constexpr const char *kCredits = "libretro-thumbnails · Redump";

} // namespace app::covers
