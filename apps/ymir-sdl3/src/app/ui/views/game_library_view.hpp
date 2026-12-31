#pragma once

// Visionmir game library: the home screen that lists the games found in the user's folders, shows their covers and
// launches them.

#include <app/ui/widgets/avatar_widgets.hpp>
#include <app/shared_context.hpp>

#include <app/services/gfx/gfx_gui_types.hpp>

#include <imgui.h>

#include <atomic>
#include <filesystem>
#include <map>
#include <mutex>
#include <optional>
#include <set>
#include <string>
#include <unordered_map>
#include <thread>
#include <vector>

namespace app::ui {

class GameLibraryView {
public:
    explicit GameLibraryView(SharedContext &context);
    ~GameLibraryView();

    /// @brief Loads the library configuration (folders, favorites, view mode) and scans the folders for games.
    void Load();

    /// @brief Draws the library inside the current ImGui window, filling the available space.
    void Display();

    /// @brief Whether the library should be shown when Visionmir starts without a game.
    bool ShowOnStartup() const {
        return m_showOnStartup;
    }

    /// @brief Visionmir: whether the library is shown in full screen (separate from the games).
    bool LibraryFullScreen() const {
        return m_libraryFullScreen;
    }
    void SetLibraryFullScreen(bool fullScreen);
    /// @brief Visionmir: returns true once after the "Tela cheia" button was clicked.
    bool ConsumeFullScreenToggle();
    /// @brief Visionmir: the narrowest window in which the top bar fits on one line (measured every frame).
    float MinWindowWidth() const {
        return m_minWindowWidth;
    }

    /// @brief Returns true once after a game was launched from the library, so that the caller can hide it.
    bool ConsumeLaunchRequest();

    /// @brief Visionmir: shows the box with the cover and the name of a game that was just opened (from anywhere).
    void NotifyGameLoaded(const std::filesystem::path &discPath);

    /// @brief Visionmir: draws that box, if it's showing. Call once per frame, after the windows.
    void DrawLaunchSplash();

    /// @brief Visionmir: "Perfil aberto em outro PC" (a profile that seems to be open on another PC). Every frame.
    void DrawProfileLockAsk();

    /// @brief Visionmir: draws the game's cover (the same one the library shows) at the cursor, fitted inside `size`,
    /// and returns the game's name as shown in the library. Used by the Cheats window.
    std::string DrawGameCover(const std::filesystem::path &discPath, ImVec2 size);

    /// @brief Visionmir: true while the big box (in the center) is showing; the Saturn waits for it before booting.
    bool LaunchSplashHoldsEmulator() const;

private:
    SharedContext &m_context;
    widgets::AvatarCache m_avatars{m_context};

    // ---------------------------------------------------------------------------------------------------------------
    // Games

    enum class Region { Unknown, Japan, USA, Europe, Brazil, Korea };

    struct Game {
        std::filesystem::path path;      // disc image file (.cue, .chd, .iso, .ccd, .mds)
        std::string title;               // cleaned-up name shown on screen
        std::string details;             // extra tags from the file name, such as "Disc 1"
        std::string format;              // file extension in upper case, such as "CHD"
        std::string folder;              // folder that holds the file, for display
        Region region = Region::Unknown; // region of the game: from the disc header, or else from the file name
        Region nameRegion = Region::Unknown; // region read from the file name
        std::filesystem::path coverPath; // cover image, empty if none was found
        ImU32 tint = 0;                  // card color used while there is no cover
    };

    std::vector<Game> m_games;

    // Visionmir: box shown when a game is opened
    struct LaunchSplash {
        bool active = false;
        int mode = 0;      // 0 = small, 1 = big (in the center)
        int position = 0;  // small box: see Settings::GUI::launchBoxPosition
        float seconds = 4; // how long it's shown
        double start = -1.0; // ImGui time of the first frame drawn
        Game game;
        std::string profile;
        bool showProfile = true; // profile name in the info line (when the profile has no box of its own)
    } m_splash;

    // Visionmir: box with the profile in use, shown with the game box
    struct ProfileSplash {
        bool active = false;
        int mode = 0;      // 0 = small, 1 = big (in the center)
        int position = 1;  // small box: see Settings::GUI::profileBoxPosition
        float seconds = 4;
        double start = -1.0;
        std::string name; // "" = default profile
    } m_profileSplash;

    void DrawGameSplash();
    void DrawProfileSplash();

    void Scan();

    // Visionmir: regions read from the disc headers ("SEGA SEGASATURN" sector), in the background. The results are
    // kept in <profile>/state/library-regions.txt (key: path, size and date of the file).
    std::map<std::string, std::string> m_headerRegions; // key -> area symbols of the header ("J", "JUE"...)
    std::map<std::string, std::string> m_headerSerials; // key -> disc code (product number), "-" if none
    std::mutex m_headerMutex;
    struct HeaderResult {
        std::string key, areas, serial;
    };
    std::vector<HeaderResult> m_headerResults; // read by the worker, applied by Display()
    std::jthread m_headerWorker;
    static std::string HeaderKey(const std::filesystem::path &path);
    void LoadHeaderCache();
    void SaveHeaderCache() const;
    void StartHeaderReader();
    void ApplyHeaderResults();
    static Region RegionFromHeader(const std::string &areas, Region nameRegion);
    static Game MakeGame(const std::filesystem::path &path);
    static std::filesystem::path FindCover(const std::filesystem::path &gamePath, bool onlyGameInFolder,
                                           const std::vector<std::filesystem::path> &coversDirs);
    // Visionmir: FindCover, then the cover downloaded from the internet (Covers/Online/<disc code>.png)
    std::filesystem::path ResolveCover(const std::filesystem::path &gamePath, bool onlyGameInFolder,
                                       Region region) const;

    // Visionmir: cover categories, each in its own folder in Covers/
    enum class CoverCategory : int { Auto = 0, USA = 1, Japan = 2 };
    std::filesystem::path CoverCategoryDir(CoverCategory category) const;
    // Category folders in the order they're searched for a game in the current format
    std::vector<std::filesystem::path> CoverSearchDirs(Region region) const;
    // Cover of a game in one category, or empty
    std::filesystem::path CoverInCategory(const std::filesystem::path &gamePath, CoverCategory category) const;
    void PrepareCoverFolders();
    void RefreshAllCovers();
    void ForgetCover(const std::filesystem::path &path); // drops a loaded cover (its file changed)

    // ---------------------------------------------------------------------------------------------------------------
    // Covers

    struct Cover {
        gfx::GUITextureHandle texture = gfx::kInvalidGUITextureHandle;
        ImVec2 size{};
        bool failed = false;
    };

    std::unordered_map<std::string, Cover> m_covers; // key: cover path as UTF-8
    // Visionmir: games looked up by DrawGameCover that are outside the library folders (key: path as UTF-8)
    std::unordered_map<std::string, Game> m_coverLookups;
    int m_coversLoadedThisFrame = 0;

    const Cover *GetCover(const Game &game);
    Cover LoadCover(const std::filesystem::path &path);

    // ---------------------------------------------------------------------------------------------------------------
    // Persistent configuration (saved in <profile>/state/library.txt)

    std::vector<std::filesystem::path> m_folders;
    std::set<std::string> m_favorites; // game paths as UTF-8
    std::map<std::string, std::string> m_customNames; // game path (UTF-8) -> name shown in the library
    bool m_gridView = true;

    // Visionmir: shape of the cards in the grid (order shown in the selector)
    enum class CoverFormat : int { Intermediate = 0, Automatic = 1, Japan = 2, USA = 3 };
    CoverFormat m_coverFormat = CoverFormat::Intermediate;
    float m_gridSize = 0.35f; // Visionmir: size of the covers in the grid, 0 = smallest, 1 = biggest
    bool m_gridSizeDirty = false;
    float FooterHeight() const;
    float FooterRowHeight() const;
    void DrawFooter(int count);
    float CoverAspect(const Game &game) const; // width / height of the game's cover in the current format
    bool m_showOnStartup = true;
    bool m_libraryFullScreen = false;
    bool m_fullScreenToggleRequested = false;
    float m_minWindowWidth = 0.0f;

    void SaveConfig() const;
    std::filesystem::path ConfigPath() const;

    bool IsFavorite(const Game &game) const;
    void ToggleFavorite(const Game &game);
    bool IsRecent(const Game &game) const;

    // ---------------------------------------------------------------------------------------------------------------
    // Folder picker (the dialog answers on another thread)

    std::mutex m_pendingFolderMutex;
    std::optional<std::filesystem::path> m_pendingFolder;

    // Visionmir: right-click menu actions
    std::mutex m_pendingCoverMutex;
    std::optional<std::pair<std::filesystem::path, std::filesystem::path>> m_pendingCover; // game, picked image
    std::filesystem::path m_coverTarget;                                                 // game waiting for a cover
    CoverCategory m_pendingCoverCategory = CoverCategory::Auto;
    CoverCategory m_coverTargetCategory = CoverCategory::Auto;
    static void OnCoverSelected(void *userdata, std::filesystem::path path, int filter);
    static void OnCoverError(void *userdata, const char *message, int filter);
    void SetCover(const std::filesystem::path &gamePath, const std::filesystem::path &image, CoverCategory category);
    void RemoveCover(const std::filesystem::path &gamePath, CoverCategory category);
    void RefreshCover(const std::filesystem::path &gamePath);

    std::filesystem::path m_renameTarget;
    char m_renameBuffer[128] = {};
    bool m_openRename = false;
    void DrawRenameDialog();

    // ---------------------------------------------------------------------------------------------------------------
    // Visionmir: online covers (Arquivo > Atualizar capas, right click > Baixar capa online). See cover_db.hpp.

public:
    /// @brief Opens the "Atualizar capas" dialog (from the Arquivo menu).
    void OpenCoverUpdater() {
        m_openCoverUpdater = true;
    }

private:
    std::filesystem::path OnlineCoverDir() const;
    std::string SerialOf(const std::filesystem::path &gamePath) const;      // disc code from the header, or ""
    std::filesystem::path OnlineCoverFile(const std::filesystem::path &gamePath) const; // where its cover goes
    std::filesystem::path ExistingOnlineCover(const std::filesystem::path &gamePath) const;
    void DrawCoverUpdater();
    void DrawCoverPicker();
    void OpenCoverPicker(const Game &game);

    enum class CoverJobStatus { Waiting, Working, BySerial, ByName, NotFound, Failed, Skipped };
    struct CoverJob {
        std::filesystem::path gamePath;
        std::string title;
        std::string serial;
        std::string regionName; // "JAPAN", "USA"... for the search by name
        std::filesystem::path target; // where the cover is saved
        CoverJobStatus status = CoverJobStatus::Waiting;
        std::string note; // code, error...
    };
    bool m_openCoverUpdater = false;
    bool m_coverRedownload = false; // "Baixar de novo as capas que vieram da internet"
    std::mutex m_coverJobsMutex;
    std::vector<CoverJob> m_coverJobs;
    // (game, cover file) written by the worker, refreshed by Display()
    std::vector<std::pair<std::filesystem::path, std::filesystem::path>> m_coverJobsDone;
    void PollCoverJobs();
    std::atomic<bool> m_coverJobsRunning{false};
    int m_coverAlreadyHad = 0;
    std::jthread m_coverWorker;

    // One game: the covers found, to pick one
    bool m_openCoverPicker = false;
    std::filesystem::path m_pickerGame;
    std::string m_pickerTitle;
    std::string m_pickerSerial;
    struct PickerCandidate {
        std::string name;               // cover name in the list
        std::string region;             // "JAPAN", "USA"...
        bool bySerial = false;          // the one of the disc code
        std::filesystem::path preview;  // downloaded image, empty until it's ready
        std::string error;
        bool done = false;
    };
    std::mutex m_pickerMutex;
    std::vector<PickerCandidate> m_pickerCandidates;
    int m_pickerChoice = 0;
    std::jthread m_pickerWorker;

    std::string m_menuMessage; // result of the last menu action (e.g. shortcut created), shown for a while
    double m_menuMessageTime = 0.0;

    void OpenAddFolderDialog();
    static void OnFolderSelected(void *userdata, std::filesystem::path path, int filter);
    static void OnFolderCancelled(void *userdata, int filter);
    static void OnFolderError(void *userdata, const char *message, int filter);
    void AddFolder(const std::filesystem::path &folder);
    void RemoveFolder(size_t index);

    // ---------------------------------------------------------------------------------------------------------------
    // View state

    enum class Filter { All, Favorites, Recent, Japan, USA, Europe, Other };

    Filter m_filter = Filter::All;
    char m_search[128] = {};
    int m_selected = -1; // index into m_games

    // Visionmir: the gamepad moves the selection and launches games in the library (and nowhere else)
    bool m_scrollToSelected = false;
    bool m_gamepadLaunch = false;
    int m_padDir = 0;
    double m_padRepeatAt = 0.0;
    bool m_padConfirmHeld = false;
    void HandleGamepad(const std::vector<int> &visible, int columns);
    bool m_launchRequested = false;

    bool PassesFilter(const Game &game) const;
    std::vector<int> VisibleGames() const;

    void Launch(const Game &game);

    void DrawSidebar(float width);
    void DrawHeader(int visibleCount);
    void DrawEmptyState();
    void DrawGrid(const std::vector<int> &visible);
    void DrawList(const std::vector<int> &visible);
    void DrawGameContextMenu(const Game &game);

    static const char *RegionCode(Region region);
    static const char *RegionName(Region region);
};

} // namespace app::ui
