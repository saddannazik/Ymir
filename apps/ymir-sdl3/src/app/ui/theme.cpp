#include "theme.hpp"

#include <algorithm>
#include <array>

namespace app::ui::theme {

namespace {

    constexpr std::array<Palette, Count> kPalettes{{
        // Default: the original Visionmir colors (the ImGui style is left as it is)
        {IM_COL32(0x0B, 0x0F, 0x1C, 255), IM_COL32(0x11, 0x16, 0x28, 255), IM_COL32(0x1D, 0x2A, 0x55, 255),
         IM_COL32(0x2F, 0x5F, 0xD0, 255), IM_COL32(0x3D, 0x7B, 0xFF, 255), IM_COL32(0xE8, 0xEC, 0xF7, 255),
         IM_COL32(0x9A, 0xA3, 0xBD, 255), IM_COL32(0x2A, 0x33, 0x52, 255), IM_COL32(0x3B, 0x5C, 0xB8, 255), false},
        // Saturn Branco: the white Japanese model; pink of the Reset button, light background
        {IM_COL32(0xEC, 0xEB, 0xE6, 255), IM_COL32(0xF7, 0xF6, 0xF2, 255), IM_COL32(0xDA, 0xD8, 0xD0, 255),
         IM_COL32(0xD6, 0x33, 0x6C, 255), IM_COL32(0xE8, 0x4A, 0x82, 255), IM_COL32(0x2B, 0x2B, 0x2E, 255),
         IM_COL32(0x6E, 0x6D, 0x72, 255), IM_COL32(0xC4, 0xC2, 0xBA, 255), IM_COL32(0xC9, 0xC7, 0xBF, 255), true},
        // Saturn Preto: the black American/European model; graphite with gray highlights
        {IM_COL32(0x0D, 0x0D, 0x0F, 255), IM_COL32(0x16, 0x16, 0x19, 255), IM_COL32(0x26, 0x26, 0x2B, 255),
         IM_COL32(0x5E, 0x5E, 0x68, 255), IM_COL32(0x9A, 0x9A, 0xA6, 255), IM_COL32(0xE6, 0xE6, 0xEA, 255),
         IM_COL32(0x8E, 0x8E, 0x98, 255), IM_COL32(0x2C, 0x2C, 0x32, 255), IM_COL32(0x2A, 0x2A, 0x30, 255), false},
        // Saturn Cinza: the first gray Japanese model; blue of the Power/Reset buttons
        {IM_COL32(0x3B, 0x3D, 0x42, 255), IM_COL32(0x46, 0x48, 0x4E, 255), IM_COL32(0x5A, 0x5D, 0x64, 255),
         IM_COL32(0x2F, 0x7D, 0xE1, 255), IM_COL32(0x4A, 0x93, 0xF0, 255), IM_COL32(0xF0, 0xF1, 0xF3, 255),
         IM_COL32(0xB6, 0xB9, 0xC0, 255), IM_COL32(0x5E, 0x61, 0x68, 255), IM_COL32(0x2B, 0x2D, 0x31, 255), false},
    }};

    int g_mode = Default;

    ImVec4 V(ImU32 c, float alpha = 1.0f) {
        ImVec4 v = ImGui::ColorConvertU32ToFloat4(c);
        v.w = alpha;
        return v;
    }

    ImVec4 Mix(ImU32 a, ImU32 b, float t, float alpha = 1.0f) {
        const ImVec4 va = ImGui::ColorConvertU32ToFloat4(a);
        const ImVec4 vb = ImGui::ColorConvertU32ToFloat4(b);
        return ImVec4(va.x + (vb.x - va.x) * t, va.y + (vb.y - va.y) * t, va.z + (vb.z - va.z) * t, alpha);
    }

    ImU32 WithAlpha(ImU32 c, int alpha) {
        return (c & ~IM_COL32_A_MASK) | ((ImU32)alpha << IM_COL32_A_SHIFT);
    }

} // namespace

const Palette &GetPalette(int mode) {
    return kPalettes[std::clamp(mode, 0, (int)Count - 1)];
}

const Palette &Current() {
    return GetPalette(g_mode);
}

int CurrentMode() {
    return g_mode;
}

void SetCurrentMode(int mode) {
    g_mode = std::clamp(mode, 0, (int)Count - 1);
}

const char *ModeName(int mode) {
    switch (mode) {
    case SaturnWhite: return "Saturn Branco";
    case SaturnBlack: return "Saturn Preto";
    case SaturnGray: return "Saturn Cinza";
    default: return "Padrão (Visionmir)";
    }
}

const char *ModeDetail(int mode) {
    switch (mode) {
    case SaturnWhite: return "modelo japonês branco";
    case SaturnBlack: return "modelo americano e europeu";
    case SaturnGray: return "primeiro modelo japonês";
    default: return "o original: azul-noite";
    }
}

void ApplyColors(ImGuiStyle &style) {
    if (g_mode == Default) {
        return;
    }
    const Palette &p = Current();
    ImVec4 *c = style.Colors;
    const float buttonAlpha = p.light ? 0.30f : 0.45f;

    c[ImGuiCol_Text] = V(p.text);
    c[ImGuiCol_TextDisabled] = Mix(p.textMuted, p.bg, 0.35f);
    // Light mode: opaque white windows (a see-through background mixed with the black behind and looked gray)
    c[ImGuiCol_WindowBg] = p.light ? V(p.panel, 1.0f) : V(p.bg, 0.97f);
    c[ImGuiCol_ChildBg] = V(p.panel, 0.45f);
    c[ImGuiCol_PopupBg] = V(p.panel, 0.98f);
    c[ImGuiCol_Border] = V(p.border);
    c[ImGuiCol_FrameBg] = V(p.frame);
    c[ImGuiCol_FrameBgHovered] = Mix(p.frame, p.accent, 0.30f);
    c[ImGuiCol_FrameBgActive] = Mix(p.frame, p.accent, 0.55f);
    // Light modes: pink window title bars (the Reset button's color, lighter so the dark title text reads well)
    c[ImGuiCol_TitleBg] = p.light ? Mix(p.panel, p.accent, 0.35f) : V(p.title);
    c[ImGuiCol_TitleBgActive] = p.light ? Mix(p.panel, p.accent, 0.55f) : Mix(p.title, p.accent, 0.35f);
    c[ImGuiCol_TitleBgCollapsed] = V(p.title, 0.6f);
    c[ImGuiCol_MenuBarBg] = V(p.panel);
    c[ImGuiCol_ScrollbarBg] = V(p.bg, 0.6f);
    c[ImGuiCol_ScrollbarGrab] = Mix(p.frame, p.textMuted, 0.25f);
    c[ImGuiCol_ScrollbarGrabHovered] = Mix(p.frame, p.textMuted, 0.45f);
    c[ImGuiCol_ScrollbarGrabActive] = V(p.accent);
    c[ImGuiCol_CheckMark] = V(p.accentBright);
    c[ImGuiCol_CheckboxSelectedBg] = V(p.accent, 0.45f);
    c[ImGuiCol_SliderGrab] = V(p.accent);
    c[ImGuiCol_SliderGrabActive] = V(p.accentBright);
    c[ImGuiCol_Button] = V(p.accent, buttonAlpha);
    c[ImGuiCol_ButtonHovered] = V(p.accent, 0.85f);
    c[ImGuiCol_ButtonActive] = V(p.accentBright);
    c[ImGuiCol_Header] = V(p.accent, buttonAlpha);
    c[ImGuiCol_HeaderHovered] = V(p.accent, 0.70f);
    c[ImGuiCol_HeaderActive] = V(p.accent);
    c[ImGuiCol_Separator] = V(p.border);
    c[ImGuiCol_SeparatorHovered] = V(p.accent, 0.78f);
    c[ImGuiCol_SeparatorActive] = V(p.accent);
    c[ImGuiCol_ResizeGrip] = V(p.accent, 0.20f);
    c[ImGuiCol_ResizeGripHovered] = V(p.accent, 0.67f);
    c[ImGuiCol_ResizeGripActive] = V(p.accent, 0.95f);
    c[ImGuiCol_InputTextCursor] = V(p.text);
    c[ImGuiCol_TabHovered] = V(p.accent, 0.80f);
    c[ImGuiCol_Tab] = Mix(p.frame, p.accent, 0.25f);
    c[ImGuiCol_TabSelected] = Mix(p.frame, p.accent, 0.55f);
    c[ImGuiCol_TabSelectedOverline] = V(p.accentBright);
    c[ImGuiCol_TabDimmed] = V(p.panel);
    c[ImGuiCol_TabDimmedSelected] = Mix(p.frame, p.accent, 0.35f);
    c[ImGuiCol_TableHeaderBg] = V(p.panel);
    c[ImGuiCol_TableBorderStrong] = V(p.border);
    c[ImGuiCol_TableBorderLight] = Mix(p.border, p.bg, 0.4f);
    c[ImGuiCol_TableRowBgAlt] = V(p.text, 0.05f);
    c[ImGuiCol_TextLink] = V(p.accentBright);
    c[ImGuiCol_TextSelectedBg] = V(p.accent, 0.35f);
    c[ImGuiCol_NavCursor] = V(p.accent);
    c[ImGuiCol_ModalWindowDimBg] = p.light ? ImVec4(0.2f, 0.2f, 0.2f, 0.30f) : ImVec4(0.0f, 0.0f, 0.0f, 0.45f);
}

ImU32 LibText() {
    return Current().text;
}
ImU32 LibTextMuted() {
    return Current().textMuted;
}
ImU32 LibAccent() {
    return Current().accent;
}
ImU32 LibAccentBright() {
    return Current().accentBright;
}
ImU32 LibCardBorder() {
    return Current().light ? IM_COL32(0, 0, 0, 30) : IM_COL32(255, 255, 255, 16);
}
ImU32 LibHoverShade() {
    if (g_mode == Default) {
        return IM_COL32(8, 11, 22, 140);
    }
    return WithAlpha(Current().bg, 140);
}

} // namespace app::ui::theme
