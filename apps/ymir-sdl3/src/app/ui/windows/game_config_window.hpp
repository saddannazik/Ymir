#pragma once

#include <app/game_config.hpp>
#include <app/ui/window_base.hpp>

#include <imgui.h>

#include <filesystem>
#include <functional>
#include <string>

namespace app::ui {

// Visionmir: "Configurar jogo": settings that apply only to one game (controllers, cartridge, region, image,
// SH-2 cache, CD speed). They're applied when the game opens and undone when it closes.
class GameConfigWindow : public WindowBase {
public:
    GameConfigWindow(SharedContext &context);

    void OpenFor(const std::filesystem::path &discPath);

    /// @brief Called every frame (even with the window closed): applies the settings of the game that was just
    /// opened and undoes the ones of the game that was closed.
    void Sync();

    /// @brief File with the settings of a game (it may not exist).
    std::filesystem::path FileFor(const std::filesystem::path &discPath) const;

    /// @brief Draws the game's cover and returns its name (set by the app, which owns the library).
    std::function<std::string(const std::filesystem::path &, ImVec2)> drawCover;

protected:
    void PrepareWindow() override;
    void DrawContents() override;

private:
    void Apply(const GameConfig &config, bool reset);
    void Restore();

    std::filesystem::path m_target;
    GameConfig m_edit;
    GameConfig m_saved;        // what the file holds (Visionmir: "Aplicar" is on only when they differ)
    bool m_appliedNotice = false; // "Aplicado no jogo e salvo"

    std::filesystem::path m_running;
    bool m_runningSynced = false;
    bool m_applied = false;
};

} // namespace app::ui
