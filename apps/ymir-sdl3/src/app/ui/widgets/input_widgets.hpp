#pragma once

#include <app/shared_context.hpp>

#include <app/input/input_bind.hpp>

#include <app/ui/widgets/unbound_actions_widget.hpp>

#include <imgui.h>

namespace app::ui::widgets {

class InputCaptureWidget {
public:
    InputCaptureWidget(SharedContext &context, UnboundActionsWidget &unboundActionsWidget);

    /// @brief Draws a button that shows the bound input and starts capturing a new one when clicked.
    /// @param[in] width the button width; 0 uses all the available width
    void DrawInputBindButton(input::InputBind &bind, size_t elementIndex, void *context, float width = 0.0f);

    /// @brief Starts capturing an input for the given bind, as if its button had been clicked.
    /// The capture popup opens the next time DrawCapturePopup() runs.
    void BeginCapture(input::InputBind &bind, size_t elementIndex, void *context);

    void DrawCapturePopup();

    /// @brief When set, binding an input clears the other inputs of the same device (the keyboard or one gamepad)
    /// in that bind, so each field holds one key and one button per controller.
    void SetOnePerDevice(bool value) {
        m_onePerDevice = value;
    }

private:
    bool m_onePerDevice = false;
    void ClearSameDevice(input::InputBind &bind, size_t keepIndex);

    SharedContext &m_context;

    input::Action::Kind m_kind;
    bool m_closePopup = false;
    bool m_capturing = false;
    bool m_openPopupRequested = false;
    bool m_popupShown = false;

    UnboundActionsWidget &m_unboundActionsWidget;

    void CaptureButton(input::InputBind &bind, size_t elementIndex, void *context);
    void CaptureTrigger(input::InputBind &bind, size_t elementIndex, void *context);
    void CaptureComboTrigger(input::InputBind &bind, size_t elementIndex, void *context);
    void CaptureAxis1D(input::InputBind &bind, size_t elementIndex, void *context, bool bipolar);
    void CaptureAxis2D(input::InputBind &bind, size_t elementIndex, void *context);

    void BindInput(input::InputBind &bind, size_t elementIndex, void *context, const input::InputEvent &event);
};

struct CrosshairParams {
    ImVec4 color;
    float radius;    // in pixels (relative to 100% display scale)
    float thickness; // in percent of radius; min 1px
    float rotation;  // in degrees

    ImVec4 strokeColor;
    float strokeThickness; // in percent of radius; min 1px
};

void Crosshair(ImDrawList *drawList, const CrosshairParams &params, ImVec2 pos);

} // namespace app::ui::widgets
