#pragma once

#include "settings_view_base.hpp"

#include "analog_pad_config_view.hpp"
#include "arcade_racer_config_view.hpp"
#include "control_pad_config_view.hpp"
#include "mission_stick_config_view.hpp"
#include "shuttle_mouse_config_view.hpp"
#include "virtua_gun_config_view.hpp"

namespace app::ui {

class InputSettingsView : public SettingsViewBase {
public:
    InputSettingsView(SharedContext &context);

    void Display();

private:
    // Visionmir: each player tab shows the controller configuration right away, like Eden
    ControlPadConfigView m_controlPadView;
    AnalogPadConfigView m_analogPadView;
    ArcadeRacerConfigView m_arcadeRacerView;
    MissionStickConfigView m_missionStickView;
    VirtuaGunConfigView m_virtuaGunView;
    ShuttleMouseConfigView m_shuttleMouseView;

    void DisplayPlayer(uint32 portIndex);
    void DisplayOptions();
};

} // namespace app::ui
