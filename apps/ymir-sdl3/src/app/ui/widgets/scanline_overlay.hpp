#pragma once

#include <app/settings.hpp>

#include <ymir/core/types.hpp>

#include <imgui.h>

namespace app::ui::widgets {

// Draws a CRT-style scanline overlay on top of the Saturn display.
//
// The overlay is drawn with ImGui primitives (semi-transparent dark bands), so it works the same on every graphics
// backend and with both the software and the hardware-accelerated renderers.
//
// - drawList: where to draw (the background draw list for the main display, or the window draw list for the
//   windowed video output)
// - center: center of the display on screen
// - unrotatedSize: size of the display before rotation (width x height of the Saturn image as drawn)
// - rotation: display rotation, so that the bands follow the Saturn's horizontal lines
// - sourceLines: number of lines in the Saturn image (e.g. 224 or 240)
// - config: user settings (enabled, intensity, thickness, softness)
void DrawScanlines(ImDrawList *drawList, ImVec2 center, ImVec2 unrotatedSize, Settings::Video::DisplayRotation rotation,
                   uint32 sourceLines, const Settings::Video::Scanlines &config);

// Visionmir: "CRT" image filter: thin dark stripes across the Saturn's horizontal lines (every 3 screen pixels), like
// the aperture grille of a CRT TV. Same parameters as DrawScanlines.
void DrawCrtMask(ImDrawList *drawList, ImVec2 center, ImVec2 unrotatedSize, Settings::Video::DisplayRotation rotation);

} // namespace app::ui::widgets
