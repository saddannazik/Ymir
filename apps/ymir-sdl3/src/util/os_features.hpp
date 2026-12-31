#pragma once

#include <filesystem>

struct SDL_Window;

namespace util::os {

/// @brief Changes window decorations depending on the operating system:
/// - Windows 11: disables rounded corners
/// @param[in] window the SDL window to manipulate
void ConfigureWindowDecorations(SDL_Window *window);

/// @brief Visionmir: sets the color of the window's title bar and of its text (0xRRGGBB), or goes back to the system
/// colors when `useDefault` is true. Only applies to Windows 11 (older versions ignore it).
void SetTitleBarColor(SDL_Window *window, bool useDefault, unsigned int captionRGB, unsigned int textRGB);

/// @brief Visionmir: the small icon of the window's title bar: the transparent version of the Visionmir icon
/// (`transparent`) or the main one (navy square). The taskbar keeps the main icon. Windows only.
void SetTitleBarIcon(SDL_Window *window, bool transparent);

/// @brief Changes the hidden attribute of a file.
/// Only applies to Windows.
/// @param[in] path the path to the file
/// @param[in] hidden the value of the hidden attribute
void SetFileHidden(std::filesystem::path path, bool hidden);

} // namespace util::os
