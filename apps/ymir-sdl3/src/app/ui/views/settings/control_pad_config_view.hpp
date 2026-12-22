#pragma once

#include "settings_view_base.hpp"

#include <app/services/gfx/gfx_gui_types.hpp>
#include <app/ui/widgets/input_widgets.hpp>
#include <app/ui/widgets/unbound_actions_widget.hpp>

#include <imgui.h>

namespace app::ui {

// Visionmir: control pad configuration page with a picture of the controller, in the style of Eden.
// The binds are listed on both sides of the picture; hovering a button on the picture highlights its bind and
// clicking it starts mapping that button.
class ControlPadConfigView : public SettingsViewBase {
public:
    ControlPadConfigView(SharedContext &context);

    void Display(Settings::Input::Port::ControlPad &controllerSettings, uint32 portIndex);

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

    void DrawBindRow(const char *label, input::InputBind &bind, uint32 portIndex, float labelWidth, float rowWidth);
    void DrawPicture(Settings::Input::Port::ControlPad::Binds &binds, uint32 portIndex, float width,
                     bool alignWithColumns);
    void DrawFullTable(Settings::Input::Port::ControlPad::Binds &binds, uint32 portIndex);
};

} // namespace app::ui
