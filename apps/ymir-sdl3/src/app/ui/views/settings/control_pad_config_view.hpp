#pragma once

#include <functional>

#include "settings_view_base.hpp"

#include <app/services/gfx/gfx_gui_types.hpp>
#include <app/ui/widgets/input_widgets.hpp>
#include <app/ui/widgets/unbound_actions_widget.hpp>

#include <imgui.h>

#include <array>
#include <unordered_set>

namespace app::ui {

// Visionmir: control pad configuration page with a picture of the controller, in the style of Eden.
// The binds are listed on both sides of the picture; hovering a button on the picture highlights its bind and
// clicking it starts mapping that button.
class ControlPadConfigView : public SettingsViewBase {
public:
    ControlPadConfigView(SharedContext &context);

    // The buttons shown on the page; the Saturn Control Pad and the 3D Control Pad share them, the 3D pad adds the
    // analog stick and the mode switch
    enum class PadKey { Up, Down, Left, Right, Start, A, B, C, X, Y, Z, L, R, DPad, Stick, Mode, Count };
    enum class PadKind { ControlPad, AnalogPad, ProPad };

    struct PadBinds {
        std::array<input::InputBind *, static_cast<size_t>(PadKey::Count)> binds{};
        input::InputBind *Get(PadKey key) const {
            return binds[static_cast<size_t>(key)];
        }
        PadBinds &Set(PadKey key, input::InputBind &bind) {
            binds[static_cast<size_t>(key)] = &bind;
            return *this;
        }
        static PadBinds From(Settings::Input::Port::ControlPad::Binds &binds);
        static PadBinds From(Settings::Input::Port::AnalogPad::Binds &binds);
    };

    // device: -1 shows the keyboard keys, 0 or more shows the buttons of that gamepad
    // inputCtx: the input context of the player (e.g. &SharedContext::controlPadInputs[port])
    // home: the Home button bind, shown under Start for player 1; nullptr hides it
    // The Pro Controller mode box of a player (Saturn Control Pad only); usable is false with the keyboard
    struct ProUi {
        Settings::Input::Port::ProController &cfg;
        bool usable;
        input::InputBind *select = nullptr; // ○ Select (player 1); nullptr hides it
        int *homeFunction = nullptr;        // what Home does (see Settings::Input::Port::homeFunction)
        int *selectFunction = nullptr;      // what Select does
    };

    // color: 0 = black, 1 = white, 2 = gray (gray exists only for the Saturn Control Pad)
    // showLeftStick: draw the left stick box under the face buttons ("Usar analógico como direcional")
    void Display(const PadBinds &binds, PadKind kind, int color, uint32 portIndex, int device, void *inputCtx,
                 input::InputBind *home = nullptr, ProUi *pro = nullptr, bool showLeftStick = false);

    // Extra content for the bottom of the left column, drawn by the next Display only (it gets the column width)
    void SetLeftExtra(std::function<void(float)> fn) {
        m_leftExtra = std::move(fn);
    }

    /// @brief Visionmir: the Padrão and Limpar buttons, drawn by the window. They go under Start/Home (center column)
    /// on the normal and 3D pages, and under the Analógicos box (right column) on the Pro page. Gets the column width.
    void SetButtonsExtra(std::function<void(float)> fn) {
        m_buttonsExtra = std::move(fn);
    }

    void RestoreDefaults(Settings::Input::Port::ControlPad::Binds &binds);
    void ClearAll(Settings::Input::Port::ControlPad::Binds &binds);
    void RestoreDefaults(Settings::Input::Port::AnalogPad::Binds &binds);
    void ClearAll(Settings::Input::Port::AnalogPad::Binds &binds);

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
    std::array<Picture, 9> m_pictures; // by PadKind and color
    static size_t PictureIndex(PadKind kind, int color) {
        return static_cast<size_t>(kind) * 3 + static_cast<size_t>(color);
    }
    void LoadPicture(PadKind kind, int color);
    // dirs: when given, the D-pad directions held move the dot too
    void DrawStickBox(const char *label, int device, bool rightStick, float size, const PadBinds *dirs = nullptr);

    // Bind under the mouse, either on the picture or in the lists, so that both can be highlighted together
    const input::InputBind *m_hoveredBind = nullptr;
    const input::InputBind *m_nextHoveredBind = nullptr;

    // Binds whose key or button is held right now, shown lit on the picture and in the fields
    std::unordered_set<const input::InputBind *> m_pressedBinds;
    void UpdatePressedBinds(const PadBinds &binds, PadKind kind, int color, int device, const input::InputBind *home);

    int m_homeCaptureTag = 0;
    input::InputBind *m_pictureHome = nullptr;   // Home bind shown on the Pro picture (◀), if any
    input::InputBind *m_pictureSelect = nullptr; // Select bind shown on the Pro picture (○), if any
    int m_selectCaptureTag = 0;

    // Pro page: fields holding a physical button that a mirror list also uses (shown in yellow)
    std::unordered_set<const input::InputBind *> m_conflictBinds;

    std::function<void(float)> m_leftExtra;
    std::function<void(float)> m_buttonsExtra;

    // Height of the side columns on the last frame, to center the picture against them
    float m_sideHeight = 0.0f;

public:
    /// @brief Visionmir: screen Y of the bottom of the left column (with the window's options) on the last frame.
    float LeftColumnBottom() const {
        return m_leftBottom;
    }

private:
    float m_leftBottom = 0.0f;

    void DrawPicture(const PadBinds &binds, PadKind kind, int color, void *inputCtx, int device, float width);
};

} // namespace app::ui
