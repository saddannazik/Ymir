#pragma once

#include <ymir/core/configuration.hpp>

#include <ymir/hw/smpc/peripheral/peripheral_defs.hpp>
#include <ymir/sys/backup_ram_defs.hpp>

#include <ymir/db/ipl_db.hpp>

#include <app/input/input_action.hpp>
#include <app/input/input_bind.hpp>
#include <app/input/input_context.hpp>
#include <app/input/input_events.hpp>

#include <app/services/gfx/gfx_types.hpp>

#include <app/profile.hpp>

#include <app/actions.hpp>
#include <app/players.hpp>
#include <app/display.hpp>

#include <ymir/util/observable.hpp>
#include <ymir/util/ratio.hpp>

#include "settings_defaults.hpp"

#include <fmt/format.h>
#include <fmt/std.h>
#include <toml++/toml.hpp>

#include <array>
#include <chrono>
#include <optional>
#include <filesystem>
#include <sstream>
#include <string>
#include <unordered_map>
#include <unordered_set>
#include <variant>

namespace app {

inline constexpr std::string_view kSettingsFile = "Ymir.toml";
inline constexpr std::string_view kGameControllerDBFile = "gamecontrollerdb.txt";

struct SettingsLoadResult {
    enum class Type { Success, TOMLParseError, UnsupportedConfigVersion };

    static SettingsLoadResult Success() {
        return {.type = Type::Success};
    }

    static SettingsLoadResult TOMLParseError(toml::parse_error error) {
        return {.type = Type::TOMLParseError, .value = error};
    }

    static SettingsLoadResult UnsupportedConfigVersion(int version) {
        return {.type = Type::UnsupportedConfigVersion, .value = version};
    }

    operator bool() {
        return type == Type::Success;
    }

    std::string string() const {
        switch (type) {
        case Type::Success: return "Success";
        case Type::TOMLParseError: //
        {
            auto &error = std::get<toml::parse_error>(value);
            std::ostringstream ss{};
            ss << error.source();
            return fmt::format("TOML parse error: {} (at {})", error.description(), ss.str());
        }
        case Type::UnsupportedConfigVersion:
            return fmt::format("Unsupported configuration version: {}", std::get<int>(value));
        default: return "Unspecified error";
        }
    }

    Type type;
    std::variant<std::monostate, toml::parse_error, int> value;
};

struct SettingsSaveResult {
    enum class Type { Success, FilesystemError };

    static SettingsSaveResult Success() {
        return {.type = Type::Success};
    }

    static SettingsSaveResult FilesystemError(std::error_code error) {
        return {.type = Type::FilesystemError, .value = error};
    }

    operator bool() {
        return type == Type::Success;
    }

    std::string string() const {
        switch (type) {
        case Type::Success: return "Success";
        case Type::FilesystemError:
            return fmt::format("Filesystem error: {}", std::get<std::error_code>(value).message());
        default: return "Unspecified error";
        }
    }

    Type type;
    std::variant<std::monostate, std::error_code> value;
};

struct SharedContext;

struct Settings {
    Settings(SharedContext &sharedCtx) noexcept;

    void ResetToDefaults();

    void BindConfiguration(ymir::core::Configuration &config);

    SettingsLoadResult Load(const std::filesystem::path &path);
    SettingsSaveResult Save();

    // Visionmir: values the settings had before a game's own settings ("Configurar jogo") were applied. While a
    // game with its own settings is running, Save() writes these instead of the game's values, so they never
    // replace the general settings in the file. Empty fields weren't changed by the game.
    struct GameOverrideOriginals {
        std::array<std::optional<ymir::peripheral::PeripheralType>, 7> portTypes{};
        std::optional<int> multitap;
        std::optional<int> cartridgeType; // Cartridge::Type
        std::optional<int> dramCapacity;  // Cartridge::DRAM::Capacity
        std::optional<bool> autodetectRegion;
        std::optional<std::vector<ymir::core::config::sys::Region>> preferredRegionOrder;
        std::optional<int> imageFilter;
        std::optional<bool> scanlinesEnabled;
        std::optional<float> scanlinesIntensity;
        std::optional<float> brightness;
        std::optional<float> contrast;
        std::optional<bool> emulateSH2Cache;
        std::optional<uint8> cdReadSpeed;
    };
    std::optional<GameOverrideOriginals> gameOverrideOriginals;

    // Auto-saves if the settings have been dirty for a while
    void CheckDirty();

    // Marks settings as dirty
    void MakeDirty();

    // Convenience method that marks settings as dirty when the parameter is true.
    // Can be used to simplify expressions.
    bool MakeDirty(bool dirty) {
        if (dirty) {
            MakeDirty();
        }
        return dirty;
    }

    // ---------------------------------------------------------------------------------------------

    std::filesystem::path path;

    struct General {
        // Visionmir: interface language (i18n::Language): 0 = Português (Brasil), 1 = English, 2 = Español.
        // English is the default for new installs; existing settings keep the language they have.
        int language = 1;

        // Visionmir: the profile folders were already brought next to the executable (custom folders from an old
        // profile copied and cleared, once)
        bool portableFolders = false;

        // Visionmir: version of the folder layout the files were moved to (copies from old folders happen only once)
        int folderLayout = 0;

        // Visionmir: user profile in use (its saves): empty = "Padrão"
        std::string profile;

        bool preloadDiscImagesToRAM;
        bool rememberLastLoadedDisc;

        bool boostEmuThreadPriority;
        bool boostProcessPriority;

        int screenshotScale;

        bool enableRewindBuffer;
        // TODO: rewind buffer size
        int rewindCompressionLevel;

        util::Observable<double> mainSpeedFactor;
        util::Observable<double> altSpeedFactor;
        util::Observable<bool> useAltSpeed;

        bool pauseWhenUnfocused;
        bool unpauseOnDiscLoad;
        bool startPaused;

        bool checkForUpdates;
        bool includeRollingBuilds;

        bool enableDiscordPresence;
    } general;

    struct GUI {
        enum class FrameRateOSDPosition { TopLeft, TopRight, BottomLeft, BottomRight };

        util::Observable<bool> overrideUIScale;
        util::Observable<double> uiScale;

        bool rememberWindowGeometry;
        bool showMessages;
        bool showGameNameOnTitleBar;
        // Visionmir: box with the cover and the name of the game, shown when a game is opened
        bool showAdvancedMenu; // Visionmir: "Avançado" menu in the menu bar (hidden by default)
        int theme;             // Visionmir: color mode (0 = default, 1 = Saturn white, 2 = black, 3 = gray)
        std::vector<int> favoriteSettingsTabs; // Visionmir: up to 3 Configurações pages shown in the library footer
        bool launchBox;
        int launchBoxMode;     // 0 = small, 1 = big (in the center)
        int launchBoxPosition; // small box: 0 = bottom left, 1 = bottom right, 2 = top left, 3 = top right,
                               // 4 = top center, 5 = bottom center
        int launchBoxSeconds;  // 2 to 8
        // Visionmir: box with the profile in use, shown with the game box (same options; never at the same place)
        bool profileBox;
        int profileBoxMode;
        int profileBoxPosition;
        int profileBoxSeconds;
        bool showPerformanceOnTitleBar;
        bool showFrameRateOSD;
        FrameRateOSDPosition frameRateOSDPosition;
        bool showSpeedIndicatorForAllSpeeds;
    } gui;

    struct System {
        util::Observable<bool> autodetectRegion;
        util::Observable<std::vector<ymir::core::config::sys::Region>> preferredRegionOrder;

        util::Observable<ymir::core::config::sys::VideoStandard> videoStandard;

        bool emulateSH2Cache;
        util::Observable<uint32> sh2ClockFactor;

        std::filesystem::path internalBackupRAMImagePath;
        bool internalBackupRAMPerGame;

        struct IPL {
            bool overrideImage;
            std::filesystem::path path;
            ymir::db::SystemVariant variant;
        } ipl;

        struct RTC {
            util::Observable<ymir::core::config::rtc::Mode> mode;

            util::Observable<ymir::core::config::rtc::HardResetStrategy> virtHardResetStrategy;
            util::Observable<sint64> virtHardResetTimestamp;
        } rtc;
    } system;

    struct Hotkeys {
        input::InputBind openSettings{actions::general::OpenSettings};
        input::InputBind toggleWindowedVideoOutput{actions::general::ToggleWindowedVideoOutput};
        input::InputBind toggleFullScreen{actions::general::ToggleFullScreen};
        input::InputBind showMessageHistory{actions::general::ShowMessageHistory};
        input::InputBind takeScreenshot{actions::general::TakeScreenshot};
        input::InputBind exitApp{actions::general::ExitApp};

        input::InputBind toggleFrameRateOSD{actions::view::ToggleFrameRateOSD};
        input::InputBind nextFrameRateOSDPos{actions::view::NextFrameRateOSDPos};
        input::InputBind prevFrameRateOSDPos{actions::view::PrevFrameRateOSDPos};
        input::InputBind rotateScreenCW{actions::view::RotateScreenCW};
        input::InputBind rotateScreenCCW{actions::view::RotateScreenCCW};

        input::InputBind toggleMute{actions::audio::ToggleMute};
        input::InputBind increaseVolume{actions::audio::IncreaseVolume};
        input::InputBind decreaseVolume{actions::audio::DecreaseVolume};

        input::InputBind loadDisc{actions::cd_drive::LoadDisc};
        input::InputBind ejectDisc{actions::cd_drive::EjectDisc};
        input::InputBind openCloseTray{actions::cd_drive::OpenCloseTray};

        input::InputBind hardReset{actions::sys::HardReset};
        input::InputBind softReset{actions::sys::SoftReset};
        input::InputBind resetButton{actions::sys::ResetButton};

        input::InputBind turboSpeed{actions::emu::TurboSpeed};
        input::InputBind turboSpeedHold{actions::emu::TurboSpeedHold};
        input::InputBind toggleAlternateSpeed{actions::emu::ToggleAlternateSpeed};
        input::InputBind increaseSpeed{actions::emu::IncreaseSpeed};
        input::InputBind decreaseSpeed{actions::emu::DecreaseSpeed};
        input::InputBind increaseSpeedLarge{actions::emu::IncreaseSpeedLarge};
        input::InputBind decreaseSpeedLarge{actions::emu::DecreaseSpeedLarge};
        input::InputBind resetSpeed{actions::emu::ResetSpeed};
        input::InputBind pauseResume{actions::emu::PauseResume};
        input::InputBind fwdFrameStep{actions::emu::ForwardFrameStep};
        input::InputBind revFrameStep{actions::emu::ReverseFrameStep};
        input::InputBind rewind{actions::emu::Rewind};
        input::InputBind toggleRewindBuffer{actions::emu::ToggleRewindBuffer};

        input::InputBind toggleDebugTrace{actions::dbg::ToggleDebugTrace};
        input::InputBind dumpMemory{actions::dbg::DumpMemory};

        struct SaveStates {
            input::InputBind quickLoad{actions::save_states::QuickLoadState};
            input::InputBind quickSave{actions::save_states::QuickSaveState};

            input::InputBind select1{actions::save_states::SelectState1};
            input::InputBind select2{actions::save_states::SelectState2};
            input::InputBind select3{actions::save_states::SelectState3};
            input::InputBind select4{actions::save_states::SelectState4};
            input::InputBind select5{actions::save_states::SelectState5};
            input::InputBind select6{actions::save_states::SelectState6};
            input::InputBind select7{actions::save_states::SelectState7};
            input::InputBind select8{actions::save_states::SelectState8};
            input::InputBind select9{actions::save_states::SelectState9};
            input::InputBind select10{actions::save_states::SelectState10};

            input::InputBind load1{actions::save_states::LoadState1};
            input::InputBind load2{actions::save_states::LoadState2};
            input::InputBind load3{actions::save_states::LoadState3};
            input::InputBind load4{actions::save_states::LoadState4};
            input::InputBind load5{actions::save_states::LoadState5};
            input::InputBind load6{actions::save_states::LoadState6};
            input::InputBind load7{actions::save_states::LoadState7};
            input::InputBind load8{actions::save_states::LoadState8};
            input::InputBind load9{actions::save_states::LoadState9};
            input::InputBind load10{actions::save_states::LoadState10};

            input::InputBind save1{actions::save_states::SaveState1};
            input::InputBind save2{actions::save_states::SaveState2};
            input::InputBind save3{actions::save_states::SaveState3};
            input::InputBind save4{actions::save_states::SaveState4};
            input::InputBind save5{actions::save_states::SaveState5};
            input::InputBind save6{actions::save_states::SaveState6};
            input::InputBind save7{actions::save_states::SaveState7};
            input::InputBind save8{actions::save_states::SaveState8};
            input::InputBind save9{actions::save_states::SaveState9};
            input::InputBind save10{actions::save_states::SaveState10};

            input::InputBind undoLoad{actions::save_states::UndoLoadState};
            input::InputBind undoSave{actions::save_states::UndoSaveState};
        } saveStates;
    } hotkeys;

    struct Input {
        struct Port {
            util::Observable<ymir::peripheral::PeripheralType> type;

            // Visionmir: the device that plays as this player. -1 is the keyboard (and mouse), 0 or more is
            // "Controle N". Only the keys or buttons of that device are active for the player.
            int device = -1;

            // Visionmir: color of the controller picture (just the look): -1 = player default (player 1 black, player
            // 2 white), 0 = black, 1 = white, 2 = gray (Saturn Control Pad only)
            int color = -1;

            // Visionmir: the Home button (player 1 only) closes the game and returns to the game library
            input::InputBind home{actions::visionmir::Home};
            input::InputBind select{actions::visionmir::Select}; // Visionmir: ○ of the modern controller
            // Visionmir: what Home and Select do (0 = off, 1 = Home, 2 = save state, 3 = load state, 4 = screenshot,
            // 5 = reset, 6 = volume up, 7 = volume down)
            int homeFunction = 1;
            int selectFunction = 0;

            // Visionmir: Pro Controller mode. With a modern controller, the shoulder buttons (⏮, ⏭) and the ◀ button
            // can each mirror a Saturn button. It is on whenever the box is checked.
            struct ProController {
                bool enabled = false;
                // ⏮, ⏭, ◀ (the last entry is unused): 0 = off, 1..9 = A, B, C, X, Y, Z, L, R, Start
                std::array<int, 4> mirror{0, 0, 0, 0};
                // Shortcuts on the left stick (up, down, left, right) while it doesn't play as the D-pad:
                // 0 = none, 1 = quick save state, 2 = quick load state, 3 = rewind, 4 = fast forward, 5 = pause,
                // 6 = screenshot, 7 = open/close tray, 8 = Home
                std::array<int, 4> stickShortcuts{0, 0, 0, 0};
            } pro;

            struct ControlPad {
                struct Binds {
                    input::InputBind a{actions::control_pad::A};
                    input::InputBind b{actions::control_pad::B};
                    input::InputBind c{actions::control_pad::C};
                    input::InputBind x{actions::control_pad::X};
                    input::InputBind y{actions::control_pad::Y};
                    input::InputBind z{actions::control_pad::Z};
                    input::InputBind l{actions::control_pad::L};
                    input::InputBind r{actions::control_pad::R};
                    input::InputBind start{actions::control_pad::Start};
                    input::InputBind up{actions::control_pad::Up};
                    input::InputBind down{actions::control_pad::Down};
                    input::InputBind left{actions::control_pad::Left};
                    input::InputBind right{actions::control_pad::Right};
                    input::InputBind dpad{actions::control_pad::DPad};
                } binds;
            } controlPad;

            struct AnalogPad {
                struct Binds {
                    input::InputBind a{actions::analog_pad::A};
                    input::InputBind b{actions::analog_pad::B};
                    input::InputBind c{actions::analog_pad::C};
                    input::InputBind x{actions::analog_pad::X};
                    input::InputBind y{actions::analog_pad::Y};
                    input::InputBind z{actions::analog_pad::Z};
                    input::InputBind l{actions::analog_pad::L};
                    input::InputBind r{actions::analog_pad::R};
                    input::InputBind start{actions::analog_pad::Start};
                    input::InputBind up{actions::analog_pad::Up};
                    input::InputBind down{actions::analog_pad::Down};
                    input::InputBind left{actions::analog_pad::Left};
                    input::InputBind right{actions::analog_pad::Right};
                    input::InputBind dpad{actions::analog_pad::DPad};
                    input::InputBind analogStick{actions::analog_pad::AnalogStick};
                    input::InputBind analogL{actions::analog_pad::AnalogL};
                    input::InputBind analogR{actions::analog_pad::AnalogR};
                    input::InputBind switchMode{actions::analog_pad::SwitchMode};
                } binds;
            } analogPad;

            struct ArcadeRacer {
                struct Binds {
                    input::InputBind a{actions::arcade_racer::A};
                    input::InputBind b{actions::arcade_racer::B};
                    input::InputBind c{actions::arcade_racer::C};
                    input::InputBind x{actions::arcade_racer::X};
                    input::InputBind y{actions::arcade_racer::Y};
                    input::InputBind z{actions::arcade_racer::Z};
                    input::InputBind start{actions::arcade_racer::Start};
                    input::InputBind gearUp{actions::arcade_racer::GearUp};
                    input::InputBind gearDown{actions::arcade_racer::GearDown};
                    input::InputBind wheelLeft{actions::arcade_racer::WheelLeft};
                    input::InputBind wheelRight{actions::arcade_racer::WheelRight};
                    input::InputBind wheel{actions::arcade_racer::AnalogWheel};
                } binds;

                util::Observable<float> sensitivity;
            } arcadeRacer;

            struct MissionStick {
                struct Binds {
                    input::InputBind a{actions::mission_stick::A};
                    input::InputBind b{actions::mission_stick::B};
                    input::InputBind c{actions::mission_stick::C};
                    input::InputBind x{actions::mission_stick::X};
                    input::InputBind y{actions::mission_stick::Y};
                    input::InputBind z{actions::mission_stick::Z};
                    input::InputBind l{actions::mission_stick::L};
                    input::InputBind r{actions::mission_stick::R};
                    input::InputBind start{actions::mission_stick::Start};
                    input::InputBind mainUp{actions::mission_stick::MainUp};
                    input::InputBind mainDown{actions::mission_stick::MainDown};
                    input::InputBind mainLeft{actions::mission_stick::MainLeft};
                    input::InputBind mainRight{actions::mission_stick::MainRight};
                    input::InputBind mainStick{actions::mission_stick::MainStick};
                    input::InputBind mainThrottle{actions::mission_stick::MainThrottle};
                    input::InputBind mainThrottleUp{actions::mission_stick::MainThrottleUp};
                    input::InputBind mainThrottleDown{actions::mission_stick::MainThrottleDown};
                    input::InputBind mainThrottleMax{actions::mission_stick::MainThrottleMax};
                    input::InputBind mainThrottleMin{actions::mission_stick::MainThrottleMin};
                    input::InputBind subUp{actions::mission_stick::SubUp};
                    input::InputBind subDown{actions::mission_stick::SubDown};
                    input::InputBind subLeft{actions::mission_stick::SubLeft};
                    input::InputBind subRight{actions::mission_stick::SubRight};
                    input::InputBind subStick{actions::mission_stick::SubStick};
                    input::InputBind subThrottle{actions::mission_stick::SubThrottle};
                    input::InputBind subThrottleUp{actions::mission_stick::SubThrottleUp};
                    input::InputBind subThrottleDown{actions::mission_stick::SubThrottleDown};
                    input::InputBind subThrottleMax{actions::mission_stick::SubThrottleMax};
                    input::InputBind subThrottleMin{actions::mission_stick::SubThrottleMin};
                    input::InputBind switchMode{actions::mission_stick::SwitchMode};
                } binds;
            } missionStick;

            struct VirtuaGun {
                struct Binds {
                    input::InputBind start{actions::virtua_gun::Start};
                    input::InputBind trigger{actions::virtua_gun::Trigger};
                    input::InputBind reload{actions::virtua_gun::Reload};
                    input::InputBind up{actions::virtua_gun::Up};
                    input::InputBind down{actions::virtua_gun::Down};
                    input::InputBind left{actions::virtua_gun::Left};
                    input::InputBind right{actions::virtua_gun::Right};
                    input::InputBind move{actions::virtua_gun::Move};
                    input::InputBind recenter{actions::virtua_gun::Recenter};
                    input::InputBind speedBoost{actions::virtua_gun::SpeedBoost};
                    input::InputBind speedToggle{actions::virtua_gun::SpeedToggle};
                } binds;

                util::Observable<float> speed;
                util::Observable<float> speedBoostFactor;

                struct Crosshair {
                    std::array<float, 4> color; // R,G,B,A
                    float radius;
                    float thickness;
                    float rotation;

                    std::array<float, 4> strokeColor; // R,G,B,A
                    float strokeThickness;
                } crosshair;
            } virtuaGun;

            struct ShuttleMouse {
                struct Binds {
                    input::InputBind start{actions::shuttle_mouse::Start};
                    input::InputBind left{actions::shuttle_mouse::Left};
                    input::InputBind middle{actions::shuttle_mouse::Middle};
                    input::InputBind right{actions::shuttle_mouse::Right};
                    input::InputBind moveUp{actions::shuttle_mouse::MoveUp};
                    input::InputBind moveDown{actions::shuttle_mouse::MoveDown};
                    input::InputBind moveLeft{actions::shuttle_mouse::MoveLeft};
                    input::InputBind moveRight{actions::shuttle_mouse::MoveRight};
                    input::InputBind move{actions::shuttle_mouse::Move};
                    input::InputBind speedBoost{actions::shuttle_mouse::SpeedBoost};
                    input::InputBind speedToggle{actions::shuttle_mouse::SpeedToggle};
                } binds;

                util::Observable<float> speed;
                util::Observable<float> speedBoostFactor;
                util::Observable<float> sensitivity;
            } shuttleMouse;
        };
        std::array<Port, kMaxPlayers> ports;

        // Visionmir: multitap (6Player). 0 = off, 1 = on port 2 (players 2 to 7 on its connectors)
        util::Observable<int> multitap;

        struct Mouse {
            enum class CaptureMode { SystemCursor, PhysicalMouse };

            util::Observable<CaptureMode> captureMode;
            bool lockToDisplay;
        } mouse;

        struct Gamepad {
            util::Observable<float> lsDeadzone;
            util::Observable<float> rsDeadzone;
            util::Observable<float> analogToDigitalSensitivity;
        } gamepad;

    } input;

    struct Video {
        enum class DisplayRotation { Normal, _90CW, _180, _90CCW };

        gfx::Backend graphicsBackend;
        std::optional<gfx::AdapterID> graphicsAdapter;

        bool forceIntegerScaling;
        bool forceAspectRatio;
        Ratio forcedAspect;
        DisplayRotation rotation;

        bool autoResizeWindow;
        bool displayVideoOutputInWindow;

        bool syncInWindowedMode;
        bool syncInFullscreenMode;
        bool useFullRefreshRateWithVideoSync;
        bool reduceLatency;

        util::Observable<bool> fullScreen;
        bool alwaysFullScreenOnGame; // Visionmir: opening a game switches to full screen
        bool doubleClickToFullScreen;

        struct FullScreenDisplay {
            std::string name; // empty = default display

            struct Bounds {
                int x, y;
            } bounds;
        } fullScreenDisplay;

        display::DisplayMode fullScreenMode;
        bool borderlessFullScreen;

        util::Observable<bool> useHardwareAcceleration;

        struct SoftwareRenderer {
            util::Observable<bool> threadedVDP1;
            util::Observable<bool> threadedVDP2;
            util::Observable<bool> threadedDeinterlacer;
        } swRenderer;

        struct Enhancements {
            util::Observable<bool> deinterlace;
            util::Observable<bool> transparentMeshes;
        } enhancements;

        // CRT-style scanline overlay drawn on top of the display
        struct Scanlines {
            bool enabled;
            float intensity; // darkness of the bands, 0.0 (invisible) to 1.0 (black)
            float thickness; // fraction of each line covered by the band, 0.1 to 0.9
            float softness;  // 0.0 = hard edges, 1.0 = fully faded edges
        } scanlines;

        // Visionmir: "Filtros de imagem"
        int imageFilter;  // 0 = none (as before), 1 = sharp (pixels), 2 = smooth, 3 = CRT (aperture grille mask)
        float brightness; // 0.5 to 1.5, 1.0 = unchanged
        float contrast;   // 0.5 to 1.5, 1.0 = unchanged
    } video;

    struct Audio {
        struct MidiPort {
            enum Type { None, Normal, Virtual };
            std::string id;
            Type type;
        };

        util::Observable<float> volume;
        util::Observable<bool> mute;

        util::Observable<bool> threadedSCSP;

        util::Observable<uint32> stepGranularity;

        util::Observable<MidiPort> midiInputPort;
        util::Observable<MidiPort> midiOutputPort;
    } audio;

    struct Cartridge {
        enum Type { None, BackupRAM, DRAM, ROM };
        Type type;

        struct BackupRAM {
            std::filesystem::path imagePath;

            enum Capacity { _4Mbit, _8Mbit, _16Mbit, _32Mbit };
            Capacity capacity;
        } backupRAM;

        struct DRAM {
            enum Capacity { _48Mbit, _32Mbit, _8Mbit };
            Capacity capacity;
        } dram;

        struct ROM {
            std::filesystem::path imagePath;
        } rom;

        bool autoLoadGameCarts;
    } cartridge;

    struct CDBlock {
        util::Observable<uint8> readSpeedFactor;
        bool useLLE;

        bool overrideROM;
        std::filesystem::path romPath;
    } cdblock;

    // ---------------------------------------------------------------------------------------------

    // Clears and rebinds all configured inputs
    void RebindInputs();

    // Visionmir: players that play now (2, or 7 with the multitap on)
    uint32 ActivePlayers() const {
        return input.multitap.Get() != 0 ? kMaxPlayers : kDirectPlayers;
    }

    // Clears an existing bind of the specified input element.
    // Returns the previously bound action, if any.
    [[nodiscard]] std::optional<input::MappedAction> UnbindInput(const input::InputElement &element);

    // Synchronizes input settings with those from the input context
    void SyncInputSettings();

    // Restores all default hotkeys.
    // Returns all unbound actions.
    [[nodiscard]] std::unordered_set<input::MappedAction> ResetHotkeys();

    // Restores all default input binds for the specified Control Pad.
    // Returns all unbound actions.
    // If useDefaults is true, restores the default binds, otherwise all binds are cleared.
    [[nodiscard]] std::unordered_set<input::MappedAction> ResetBinds(Input::Port::ControlPad::Binds &binds,
                                                                     bool useDefaults);

    // Restores all default input binds for the specified 3D Control Pad.
    // Returns all unbound actions.
    // If useDefaults is true, restores the default binds, otherwise all binds are cleared.
    [[nodiscard]] std::unordered_set<input::MappedAction> ResetBinds(Input::Port::AnalogPad::Binds &binds,
                                                                     bool useDefaults);

    // Restores all default input binds for the specified Arcade Racer controller.
    // Returns all unbound actions.
    // If useDefaults is true, restores the default binds, otherwise all binds are cleared.
    [[nodiscard]] std::unordered_set<input::MappedAction> ResetBinds(Input::Port::ArcadeRacer::Binds &binds,
                                                                     bool useDefaults);

    // Restores all default input binds for the specified Mission Stick controller.
    // Returns all unbound actions.
    // If useDefaults is true, restores the default binds, otherwise all binds are cleared.
    [[nodiscard]] std::unordered_set<input::MappedAction> ResetBinds(Input::Port::MissionStick::Binds &binds,
                                                                     bool useDefaults);

    // Restores all default input binds for the specified Virtua Gun controller.
    // Returns all unbound actions.
    // If useDefaults is true, restores the default binds, otherwise all binds are cleared.
    [[nodiscard]] std::unordered_set<input::MappedAction> ResetBinds(Input::Port::VirtuaGun::Binds &binds,
                                                                     bool useDefaults);

    // Restores all default input binds for the specified Shuttle Mouse controller.
    // Returns all unbound actions.
    // If useDefaults is true, restores the default binds, otherwise all binds are cleared.
    [[nodiscard]] std::unordered_set<input::MappedAction> ResetBinds(Input::Port::ShuttleMouse::Binds &binds,
                                                                     bool useDefaults);

private:
    SharedContext &m_context;

    bool m_dirty = false;
    std::chrono::steady_clock::time_point m_dirtyTimestamp;

    struct InputMap {
        std::unordered_map<input::Action, std::unordered_set<input::InputBind *>> map;
        void *context = nullptr;
    };

    InputMap m_actionInputs;
    std::array<InputMap, kMaxPlayers> m_controlPadInputs;
    std::array<InputMap, kMaxPlayers> m_analogPadInputs;
    std::array<InputMap, kMaxPlayers> m_arcadeRacerInputs;
    std::array<InputMap, kMaxPlayers> m_missionStickInputs;
    std::array<InputMap, kMaxPlayers> m_virtuaGunInputs;
    std::array<InputMap, kMaxPlayers> m_shuttleMouseInputs;

    // Visionmir: the Home button of player 1, which follows player 1's device
    InputMap m_homeInputs;
    void ApplyProMirrors();
    int m_homeContextTag = 0;

    InputMap &GetInputMapForContext(void *context);

    struct RebindContext {
        RebindContext(Settings &settings)
            : m_sharedCtx(settings.m_context)
            , m_settings(settings) {}

        void Rebind(input::InputBind &bind, const std::array<input::InputElement, input::kNumBindsPerInput> &defaults);

        std::unordered_set<input::MappedAction> GetReplacedActions() const {
            return m_replacedActions;
        }

    private:
        SharedContext &m_sharedCtx;
        Settings &m_settings;

        std::unordered_set<input::MappedAction> m_previousActions{};
        std::unordered_set<input::MappedAction> m_replacedActions{};
    };

    std::filesystem::path Proximate(ProfilePath base, std::filesystem::path path) const;
    std::filesystem::path Absolute(ProfilePath base, std::filesystem::path path) const;
};

const char *BupCapacityShortName(Settings::Cartridge::BackupRAM::Capacity capacity);
const char *BupCapacityLongName(Settings::Cartridge::BackupRAM::Capacity capacity);
Settings::Cartridge::BackupRAM::Capacity SizeToCapacity(uint32 size);
ymir::bup::BackupMemorySize CapacityToBupSize(Settings::Cartridge::BackupRAM::Capacity capacity);
uint32 CapacityToSize(Settings::Cartridge::BackupRAM::Capacity capacity);
uint32 BupSizeToSize(ymir::bup::BackupMemorySize bupSize);

} // namespace app
