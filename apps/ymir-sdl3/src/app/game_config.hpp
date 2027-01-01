#pragma once

// Visionmir: a game's own settings ("Configurar jogo"). Each value is -1 ("Usar o padrão") or the value that the
// game uses instead of the general setting. Saved per game in Save/Config/<game>.txt.

#include <array>
#include <filesystem>

namespace app {

struct GameConfig {
    std::array<int, 2> portType{-1, -1}; // ymir::peripheral::PeripheralType of players 1 and 2
    int multitap = -1;                   // 0 = off, 1 = on port 2
    int cartridge = -1;                  // 0 = none, 1 = 1 MB RAM, 2 = 4 MB RAM, 3 = backup memory
    int region = -1;                     // preferred region: 0 = Japan, 1 = North America, 2 = Europe, 3 = Asia
    int imageFilter = -1;                // 0..3, like Settings::Video::imageFilter
    int scanlines = -1;                  // 0 = off, 1 = on
    int scanlinesIntensity = -1;         // percent (darkness of the lines)
    int brightness = -1;                 // percent
    int contrast = -1;                   // percent
    int sh2Cache = -1;                   // 0 = off, 1 = on
    int cdSpeed = -1;                    // CD read speed factor (2 = 2x)

    bool Any() const;
    bool operator==(const GameConfig &) const = default;
    /// @brief True if it changes something that only takes effect after a reset (cartridge, region, SH-2 cache).
    bool NeedsReset() const;
};

GameConfig LoadGameConfig(const std::filesystem::path &file);
bool SaveGameConfig(const std::filesystem::path &file, const GameConfig &config);

} // namespace app
