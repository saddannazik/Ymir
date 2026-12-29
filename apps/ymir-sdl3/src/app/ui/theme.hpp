#pragma once

// Visionmir: color modes of the interface ("Modo" in Configurações > Interface), based on the Sega Saturn models

#include <imgui.h>

namespace app::ui::theme {

enum Mode : int {
    Default = 0, // Visionmir's night blue (the original colors)
    SaturnWhite = 1,
    SaturnBlack = 2,
    SaturnGray = 3,
    Count = 4,
};

// Base colors of a mode (also used for the previews in the settings)
struct Palette {
    ImU32 bg;           // windows and library background
    ImU32 panel;        // side panels, menu bar, popups
    ImU32 frame;        // fields, sliders, inactive items
    ImU32 accent;       // selected items, check marks, buttons
    ImU32 accentBright; // highlights (bars, hover)
    ImU32 text;
    ImU32 textMuted;
    ImU32 border;
    ImU32 title;        // window title bar
    bool light;         // dark text on a light background
};

const Palette &GetPalette(int mode);
const Palette &Current();
int CurrentMode();
void SetCurrentMode(int mode);
const char *ModeName(int mode);    // Portuguese name, for TR()
const char *ModeDetail(int mode);  // Portuguese description, for TR()

// Overrides the ImGui colors for the current mode (the default mode keeps the colors already in the style)
void ApplyColors(ImGuiStyle &style);

// Colors of the game library, following the mode
ImU32 LibText();
ImU32 LibTextMuted();
ImU32 LibAccent();
ImU32 LibAccentBright();
ImU32 LibCardBorder();
ImU32 LibHoverShade();

} // namespace app::ui::theme
