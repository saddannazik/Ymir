#pragma once

#include <app/players.hpp>
#include <app/ui/window_base.hpp>

#include <app/ui/views/settings/analog_pad_config_view.hpp>
#include <app/ui/views/settings/arcade_racer_config_view.hpp>
#include <app/ui/views/settings/control_pad_config_view.hpp>
#include <app/ui/views/settings/mission_stick_config_view.hpp>
#include <app/ui/views/settings/shuttle_mouse_config_view.hpp>
#include <app/ui/views/settings/virtua_gun_config_view.hpp>

#include <ymir/hw/smpc/peripheral/peripheral_defs.hpp>

#include <array>

namespace app::ui {

// Visionmir: the Controles window, in the style of Mega Blastem. One tab per player, the device, controller type and
// dead zone on top, the buttons around a picture of the controller, and OK/Cancel at the bottom.
class PeripheralConfigWindow : public WindowBase {
public:
    PeripheralConfigWindow(SharedContext &context);

    void Open(uint32 portIndex, uint32 slotIndex);
    bool IsOpen() const {
        return WindowBase::Open;
    }

protected:
    void PrepareWindow() override;
    void DrawContents() override;

private:
    uint32 m_portIndex = 0;
    uint32 m_slotIndex = 0;
    bool m_selectTab = false;

    ControlPadConfigView m_controlPadView;
    AnalogPadConfigView m_analogPadView;
    ArcadeRacerConfigView m_arcadeRacerView;
    MissionStickConfigView m_missionStickView;
    VirtuaGunConfigView m_virtuaGunView;
    ShuttleMouseConfigView m_shuttleMouseView;

    // What the settings were when the window was opened, so that Cancelar can put them back
    static constexpr size_t kNumPadBinds = 14;
    using BindElements = std::array<input::InputElement, input::kNumBindsPerInput>;
    struct Snapshot {
        std::array<std::array<BindElements, kNumPadBinds>, kMaxPlayers> controlPad;
        std::array<std::array<BindElements, 18>, kMaxPlayers> analogPad;
        std::array<ymir::peripheral::PeripheralType, kMaxPlayers> type;
        std::array<int, kMaxPlayers> device{};
        std::array<int, kMaxPlayers> color{};
        BindElements home{};
        BindElements select{};
        int homeFunction = 1;
        int selectFunction = 0;
        std::array<bool, kMaxPlayers> proEnabled{};
        std::array<std::array<int, 4>, kMaxPlayers> proMirror{};
        std::array<std::array<int, 4>, kMaxPlayers> stickShortcuts{};
        int multitap = 0;
        float deadzone = 0.0f;
        bool valid = false;
    };
    Snapshot m_snapshot;
    void TakeSnapshot();
    void RestoreSnapshot();

    void DrawPlayer(uint32 portIndex);
    void DrawTopRow(uint32 portIndex);
};

} // namespace app::ui
