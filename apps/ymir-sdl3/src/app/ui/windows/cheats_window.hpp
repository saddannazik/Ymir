#pragma once

#include <app/cheats.hpp>
#include <app/cheats_online.hpp>
#include <app/ui/window_base.hpp>

#include <atomic>
#include <filesystem>
#include <functional>
#include <mutex>
#include <string>
#include <thread>
#include <vector>

namespace app::ui {

// Visionmir: the game's cheats (Action Replay codes), opened from the library (right click > Cheats...) or from
// Emulação > Cheats... while playing.
class CheatsWindow : public WindowBase {
public:
    CheatsWindow(SharedContext &context);
    ~CheatsWindow();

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
    void DrawOnline();
    void OpenOnline();
    void StartDownload();
    void PollDownload();
    void RunOnlineSearch();

    std::filesystem::path m_target; // Game shown in the window
    cheats::GameCheats m_data;      // Its cheats (with the changes not saved yet)
    cheats::GameCheats m_saved;     // Its cheats as saved (Visionmir: changes only count after OK)

    int CountChanges(std::vector<char> *changedRows) const;

    std::filesystem::path m_running;     // Game being played
    cheats::GameCheats m_runningData;    // Its cheats (what the emulator uses)
    bool m_runningSynced = false;

    int m_selected = -1;

    // Add/edit dialog
    bool m_openEditor = false;
    int m_editIndex = -1; // -1 = new cheat
    std::string m_editName;
    std::string m_editCodes;

    // "Procurar online" dialog
    std::string m_targetTitle; // Name shown in the window (the library's)
    bool m_openOnline = false;
    bool m_onlineLoaded = false;
    cheats::online::Database m_online;
    std::string m_onlineQuery;
    std::string m_discRegion;
    std::vector<int> m_onlineResults;
    int m_onlineGame = -1; // index into m_online.games
    std::vector<char> m_onlineChecked;

    // Download (on its own thread)
    enum DownloadState : int { DownloadIdle = 0, DownloadRunning = 1, DownloadDone = 2, DownloadFailed = 3 };
    std::thread m_downloadThread;
    std::atomic<int> m_downloadState{DownloadIdle};
    std::mutex m_downloadMutex;
    std::string m_downloadData;
    std::string m_downloadError;
    std::string m_onlineError; // shown in the dialog
};

} // namespace app::ui
