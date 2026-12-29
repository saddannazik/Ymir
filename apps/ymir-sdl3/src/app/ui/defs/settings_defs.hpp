#pragma once

#include <app/ui/fonts/IconsMaterialSymbols.h>

#include <array>

namespace app::ui {

enum class SettingsTab { None, General, Profiles, GUI, Hotkeys, System, IPL, Input, Video, Audio, Cartridge, CDBlock, Tweaks };

// Visionmir: pages of the Configurações window, in the order of its side menu (icon and Portuguese name)
struct SettingsCategory {
    SettingsTab tab;
    const char *icon;
    const char *label;
};
inline constexpr std::array<SettingsCategory, 12> kSettingsCategories{{
    {SettingsTab::General, ICON_MS_TUNE, "Geral"},
    {SettingsTab::Profiles, ICON_MS_ACCOUNT_CIRCLE, "Perfis"},
    {SettingsTab::GUI, ICON_MS_PALETTE, "Interface"},
    {SettingsTab::Video, ICON_MS_TV, "Vídeo"},
    {SettingsTab::Audio, ICON_MS_VOLUME_UP, "Áudio"},
    {SettingsTab::Input, ICON_MS_SPORTS_ESPORTS, "Controles"},
    {SettingsTab::Hotkeys, ICON_MS_KEYBOARD, "Atalhos"},
    {SettingsTab::System, ICON_MS_MEMORY, "Sistema"},
    {SettingsTab::IPL, ICON_MS_DEVELOPER_BOARD, "BIOS (IPL)"},
    {SettingsTab::Cartridge, ICON_MS_SD_CARD, "Cartucho"},
    {SettingsTab::CDBlock, ICON_MS_ALBUM, "Drive de CD"},
    {SettingsTab::Tweaks, ICON_MS_BUILD, "Ajustes"},
}};

} // namespace app::ui
