#pragma once

#include <app/settings.hpp>

#include <chrono>
#include <filesystem>
#include <vector>

namespace app::screenshot {

/// @brief Framebuffer screenshot data pending rotation/scaling and writing to disk.
struct Screenshot {
    std::vector<uint32> fb;
    uint32 fbWidth, fbHeight;
    uint32 fbScaleX, fbScaleY;
    int ssScale;
    Settings::Video::DisplayRotation rotation;
    std::chrono::system_clock::time_point timestamp;
    // Visionmir: subfolder of the game (same name as its save states folder); empty = the main folder
    std::filesystem::path folder;
};

} // namespace app::screenshot
