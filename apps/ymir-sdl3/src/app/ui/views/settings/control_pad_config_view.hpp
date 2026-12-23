#pragma once

#include "settings_view_base.hpp"

#include <app/services/gfx/gfx_gui_types.hpp>
#include <app/ui/widgets/input_widgets.hpp>
#include <app/ui/widgets/unbound_actions_widget.hpp>

#include <imgui.h>

#include <unordered_set>

namespace app::ui {

// Visionmir: control pad configuration page with a picture of the controller, in the style of Eden.
// The binds are listed on both sides of the picture; hovering a button on the picture highlights its bind and
// clicking it starts mapping that button.
class ControlPadConfigView : public SettingsViewBase {
public:
    ControlPadConfigView(SharedContext &context);

    // device: -1 shows the keyboard keys, 0 or more shows the buttons of that gamepad
    // home: the Home button bind, shown under Start for player 1; nullptr hides it
    void Display(Settings::Input::Port::ControlPad &controllerSettings, uint32 portIndex, int device,
                 input::InputBind *home = nullptr);

    void RestoreDefaults(Settings::Input::Port::ControlPad::Binds &binds);
    void ClearAll(Settings::Input::Port::ControlPad::Binds &binds);

    // Which of the bind's slots belongs to the device: the first one already used by it, or else the first free one
    static size_t SlotFor(const input::InputBind &bind, int device);

private:
    widgets::InputCaptureWidget m_inputCaptureWidget;
    widgets::UnboundActionsWidget m_unboundActionsWidget;

    // Controller picture, loaded from the embedded resources the first time the page is shown
    struct Picture {
        gfx::GUITextureHandle texture = gfx::kInvalidGUITextureHandle;
        ImVec2 size{};
        bool loaded = false;
        bool failed = false;
    };
    Picture m_picture;
    void LoadPicture();

    // Bind under the mouse, either on the picture or in the lists, so that both can be highlighted together
    const input::InputBind *m_hoveredBind = nullptr;
    const input::InputBind *m_nextHoveredBind = nullptr;

    // Binds whose key or button is held right now, shown lit on the picture and in the fields
    std::unordered_set<const input::InputBind *> m_pressedBinds;
    void UpdatePressedBinds(Settings::Input::Port::ControlPad::Binds &binds, int device);

    int m_homeCaptureTag = 0;

    // Height of the side columns on the last frame, to center the picture against them
    float m_sideHeight = 0.0f;

    void DrawPicture(Settings::Input::Port::ControlPad::Binds &binds, uint32 portIndex, int device, float width);
};

} // namespace app::ui
