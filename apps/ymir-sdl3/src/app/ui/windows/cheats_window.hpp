#pragma once

#include <app/cheats.hpp>
#include <app/ui/window_base.hpp>

#include <filesystem>
#include <functional>
#include <string>

namespace app::ui {

// Visionmir: the game's cheats (Action Replay codes), opened from the library (right click > Cheats...) or from
// Emulação > Cheats... while playing.
class CheatsWindow : public WindowBase {
public:
    CheatsWindow(SharedContext &context);

    /// @brief Opens the window for the given game (disc image file).
    void OpenFor(const std::filesystem::path &discPath);

    /// @brief Called every frame (even with the window closed): loads the cheats of the game that was just opened and
    /// sends them to the emulator.
    void Sync();

    /// @brief Draws the game's cover at the cursor (fitted in the size) and returns its name; set by the app, which
    /// owns the game library.
    std::function<std::string(const std::filesystem::path &, ImVec2)> drawCover;

protected:
    void PrepareWindow() override;
    void DrawContents() override;

private:
    std::filesystem::path FileFor(const std::filesystem::path &discPath) const;
    void SaveTarget();
    void PushRunning();
    void DrawEditor();

    std::filesystem::path m_target; // Game shown in the window
    cheats::GameCheats m_data;      // Its cheats

    std::filesystem::path m_running;     // Game being played
    cheats::GameCheats m_runningData;    // Its cheats (what the emulator uses)
    bool m_runningSynced = false;

    int m_selected = -1;

    // Add/edit dialog
    bool m_openEditor = false;
    int m_editIndex = -1; // -1 = new cheat
    std::string m_editName;
    std::string m_editCodes;
};

} // namespace app::ui
