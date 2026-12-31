#include <app/ui/theme.hpp>
#include "control_pad_config_view.hpp"

#include <app/events/gui_event_factory.hpp>
#include <app/i18n.hpp>
#include <app/imgui_data.hpp>
#include <app/services/graphics_service.hpp>
#include <app/ui/fonts/IconsMaterialSymbols.h>
#include <app/input/input_backend_sdl3.hpp>

#include <SDL3/SDL_keyboard.h>

#include <cmrc/cmrc.hpp>
#include <stb_image.h>

#include <algorithm>
#include <array>
#include <cmath>
#include <cstring>
#include <memory>
#include <span>
#include <vector>

CMRC_DECLARE(Ymir_sdl3_rc);

namespace app::ui {

namespace {

    // Visionmir: the colors follow the Modo: blue (Padrão), pink (Saturn Branco), silver (Saturn Preto), the mode's
    // blue (Saturn Cinza)
    bool LightMode() {
        return app::ui::theme::Current().light;
    }
    struct PadColors {
        ImU32 accent;
        ImVec4 label, labelActive, section;
        ImU32 frame, stickBg, stickBorder, stickGrid, stickDot;
    };
    const PadColors &PadCol() {
        static const PadColors kNavy{IM_COL32(0x3D, 0x7B, 0xFF, 255), {0.79f, 0.82f, 0.90f, 1.0f},
                                     {0.56f, 0.69f, 1.0f, 1.0f},     {0.60f, 0.64f, 0.74f, 1.0f},
                                     IM_COL32(255, 255, 255, 45),    IM_COL32(0x0B, 0x0F, 0x1C, 255),
                                     IM_COL32(0x34, 0x3E, 0x62, 255), IM_COL32(0x2A, 0x33, 0x52, 255),
                                     IM_COL32(0x9A, 0xA3, 0xBD, 255)};
        static const PadColors kWhite{IM_COL32(0xD6, 0x33, 0x6C, 255), {0.10f, 0.10f, 0.11f, 1.0f},
                                      {0.84f, 0.20f, 0.42f, 1.0f},     {0.17f, 0.17f, 0.18f, 1.0f},
                                      IM_COL32(0x6E, 0x6C, 0x66, 255), IM_COL32(0xFF, 0xFF, 0xFF, 255),
                                      IM_COL32(0x6E, 0x6C, 0x66, 255), IM_COL32(0xC9, 0xC7, 0xBF, 255),
                                      IM_COL32(0xD6, 0x33, 0x6C, 255)};
        static const PadColors kBlack{IM_COL32(0xB4, 0xB4, 0xBE, 255), {0.90f, 0.90f, 0.92f, 1.0f},
                                      {0.86f, 0.86f, 0.90f, 1.0f},     {0.56f, 0.56f, 0.60f, 1.0f},
                                      IM_COL32(0x4A, 0x4A, 0x52, 255), IM_COL32(0x0D, 0x0D, 0x0F, 255),
                                      IM_COL32(0x3A, 0x3A, 0x42, 255), IM_COL32(0x2C, 0x2C, 0x32, 255),
                                      IM_COL32(0x9A, 0x9A, 0xA6, 255)};
        static const PadColors kGray{IM_COL32(0x4A, 0x93, 0xF0, 255), {0.94f, 0.95f, 0.95f, 1.0f},
                                     {0.55f, 0.75f, 1.0f, 1.0f},     {0.71f, 0.73f, 0.75f, 1.0f},
                                     IM_COL32(0x6A, 0x6D, 0x75, 255), IM_COL32(0x2B, 0x2D, 0x31, 255),
                                     IM_COL32(0x6A, 0x6D, 0x75, 255), IM_COL32(0x4A, 0x4D, 0x54, 255),
                                     IM_COL32(0x2F, 0x7D, 0xE1, 255)};
        switch (app::ui::theme::CurrentMode()) {
        case app::ui::theme::SaturnWhite: return kWhite;
        case app::ui::theme::SaturnBlack: return kBlack;
        case app::ui::theme::SaturnGray: return kGray;
        default: return kNavy;
        }
    }
    #define kColAccent (PadCol().accent)
    #define kColAccentFill ((PadCol().accent & 0x00FFFFFF) | (70u << 24))
    #define kColHint (LightMode() ? IM_COL32(0, 0, 0, 50) : IM_COL32(255, 255, 255, 40))
    constexpr ImU32 kColPressed = IM_COL32(0x3F, 0xCF, 0x8E, 255);
    constexpr ImU32 kColPressedFill = IM_COL32(0x3F, 0xCF, 0x8E, 110);
    // Light modes: dark text (black labels, dark gray section titles, pink when highlighted)
    #define kColLabel (PadCol().label)
    #define kColLabelActive (PadCol().labelActive)
    #define kColSection (PadCol().section)

    // Where each button is on the picture, as fractions of its width and height, and the hotspot radius as a fraction
    // of the picture width. L and R are on the top edge of the controller, so they get a spot near the shoulders.
    using Key = ControlPadConfigView::PadKey;
    struct Hotspot {
        Key key;
        float x, y, radius;
        const char *name;
    };
    constexpr std::array<Hotspot, 13> kControlPadHotspots{{
        {Key::Up, 0.2431f, 0.3564f, 0.032f, "Cima"},
        {Key::Down, 0.2431f, 0.5773f, 0.032f, "Baixo"},
        {Key::Left, 0.1686f, 0.4669f, 0.032f, "Esquerda"},
        {Key::Right, 0.3183f, 0.4669f, 0.032f, "Direita"},
        {Key::Start, 0.4882f, 0.6084f, 0.034f, "Start"},
        {Key::X, 0.6242f, 0.4639f, 0.034f, "X"},
        {Key::Y, 0.6915f, 0.3865f, 0.034f, "Y"},
        {Key::Z, 0.7895f, 0.3514f, 0.034f, "Z"},
        {Key::A, 0.6484f, 0.6295f, 0.038f, "A"},
        {Key::B, 0.7386f, 0.5492f, 0.038f, "B"},
        {Key::C, 0.8510f, 0.4970f, 0.038f, "C"},
        // L and R on the top edge of the shoulders, like on the white controller
        {Key::L, 0.1944f, 0.1177f, 0.034f, "L"},
        {Key::R, 0.8056f, 0.1177f, 0.034f, "R"},
    }};
    constexpr std::array<Hotspot, 15> kAnalogPadHotspots{{
        {Key::Up, 0.2938f, 0.5734f, 0.0334f, "Cima"},
        {Key::Down, 0.2938f, 0.7022f, 0.0334f, "Baixo"},
        {Key::Left, 0.2254f, 0.6357f, 0.0334f, "Esquerda"},
        {Key::Right, 0.3648f, 0.6357f, 0.0334f, "Direita"},
        {Key::Start, 0.5192f, 0.7313f, 0.0459f, "Start"},
        {Key::Mode, 0.5150f, 0.8410f, 0.0459f, "Modo (analógico/digital)"},
        {Key::X, 0.6377f, 0.4488f, 0.0417f, "X"},
        {Key::Y, 0.7362f, 0.4031f, 0.0417f, "Y"},
        {Key::Z, 0.8573f, 0.3698f, 0.0417f, "Z"},
        {Key::A, 0.6653f, 0.5776f, 0.0417f, "A"},
        {Key::B, 0.7629f, 0.5219f, 0.0417f, "B"},
        {Key::C, 0.9015f, 0.4862f, 0.0417f, "C"},
        {Key::Stick, 0.2110f, 0.3450f, 0.0850f, "Analógico (alavanca 3D)"},
        {Key::L, 0.1300f, 0.2000f, 0.0500f, "L"},
        {Key::R, 0.8700f, 0.2000f, 0.0500f, "R"},
    }};

    // The modern "Pro" controller: L and R are on its back, so their spots sit on the top edge, by the shoulders
    constexpr std::array<Hotspot, 13> kProPadHotspots{{
        {Key::L, 0.2000f, 0.0450f, 0.0400f, "ZL"},
        {Key::R, 0.8000f, 0.0450f, 0.0400f, "ZR"},
        // D-pad: on the arms of the cross, like on the Saturn Control Pad
        {Key::Up, 0.2256f, 0.3436f, 0.032f, "Cima"},
        {Key::Down, 0.2256f, 0.5560f, 0.032f, "Baixo"},
        {Key::Left, 0.1633f, 0.4498f, 0.032f, "Esquerda"},
        {Key::Right, 0.2878f, 0.4498f, 0.032f, "Direita"},
        {Key::Start, 0.4978f, 0.5200f, 0.035f, "Start"},
        {Key::X, 0.6816f, 0.4334f, 0.037f, "X"},
        {Key::Y, 0.7583f, 0.3369f, 0.037f, "Y"},
        {Key::Z, 0.8436f, 0.2687f, 0.037f, "Z"},
        {Key::A, 0.7128f, 0.6067f, 0.037f, "A"},
        {Key::B, 0.8062f, 0.5125f, 0.037f, "B"},
        {Key::C, 0.9059f, 0.4420f, 0.037f, "C"},
    }};

    // Player 2's controllers are white (just the look). They are other photos, so their buttons sit elsewhere.
    constexpr std::array<Hotspot, 13> kControlPadWhiteHotspots{{
        // D-pad: on the arrows of the cross, like on the black controller
        {Key::Up, 0.2511f, 0.4148f, 0.0320f, "Cima"},
        {Key::Down, 0.2511f, 0.6437f, 0.0320f, "Baixo"},
        {Key::Left, 0.1733f, 0.5318f, 0.0320f, "Esquerda"},
        {Key::Right, 0.3278f, 0.5318f, 0.0320f, "Direita"},
        {Key::Start, 0.4980f, 0.6636f, 0.0327f, "Start"},
        {Key::X, 0.6438f, 0.5117f, 0.0392f, "X"},
        {Key::Y, 0.7222f, 0.4205f, 0.0392f, "Y"},
        {Key::Z, 0.8150f, 0.3698f, 0.0392f, "Z"},
        {Key::A, 0.6732f, 0.6687f, 0.0392f, "A"},
        {Key::B, 0.7712f, 0.5805f, 0.0392f, "B"},
        {Key::C, 0.8771f, 0.5187f, 0.0392f, "C"},
        {Key::L, 0.1941f, 0.1520f, 0.0340f, "L"},
        {Key::R, 0.8059f, 0.1520f, 0.0340f, "R"},
    }};
    constexpr std::array<Hotspot, 13> kControlPadGrayHotspots{{
        // D-pad: on the arrows of the cross, like on the black controller
        {Key::Up, 0.2556f, 0.3931f, 0.0320f, "Cima"},
        {Key::Down, 0.2556f, 0.6448f, 0.0320f, "Baixo"},
        {Key::Left, 0.1833f, 0.5172f, 0.0320f, "Esquerda"},
        {Key::Right, 0.3278f, 0.5172f, 0.0320f, "Direita"},
        {Key::Start, 0.4990f, 0.6314f, 0.0328f, "Start"},
        {Key::X, 0.6334f, 0.4633f, 0.0393f, "X"},
        {Key::Y, 0.7174f, 0.3921f, 0.0393f, "Y"},
        {Key::Z, 0.8111f, 0.3360f, 0.0393f, "Z"},
        {Key::A, 0.6649f, 0.6365f, 0.0393f, "A"},
        {Key::B, 0.7646f, 0.5550f, 0.0393f, "B"},
        {Key::C, 0.8715f, 0.4969f, 0.0393f, "C"},
        {Key::L, 0.1750f, 0.1527f, 0.0341f, "L"},
        {Key::R, 0.8250f, 0.1527f, 0.0341f, "R"},
    }};
    constexpr std::array<Hotspot, 15> kAnalogPadWhiteHotspots{{
        {Key::Up, 0.2913f, 0.5437f, 0.0373f, "Cima"},
        {Key::Down, 0.2913f, 0.6755f, 0.0373f, "Baixo"},
        {Key::Left, 0.2224f, 0.6096f, 0.0373f, "Esquerda"},
        {Key::Right, 0.3602f, 0.6096f, 0.0373f, "Direita"},
        {Key::Start, 0.5137f, 0.7216f, 0.0456f, "Start"},
        {Key::Mode, 0.5129f, 0.8150f, 0.0456f, "Modo (analógico/digital)"},
        {Key::X, 0.6274f, 0.4366f, 0.0456f, "X"},
        {Key::Y, 0.7311f, 0.3937f, 0.0456f, "Y"},
        {Key::Z, 0.8448f, 0.3666f, 0.0456f, "Z"},
        {Key::A, 0.6564f, 0.5601f, 0.0456f, "A"},
        {Key::B, 0.7726f, 0.5124f, 0.0456f, "B"},
        {Key::C, 0.8929f, 0.4843f, 0.0456f, "C"},
        {Key::Stick, 0.2025f, 0.3460f, 0.0910f, "Analógico (alavanca 3D)"},
        {Key::L, 0.1300f, 0.2000f, 0.0500f, "L"},
        {Key::R, 0.8700f, 0.2000f, 0.0500f, "R"},
    }};
    constexpr std::array<Hotspot, 13> kProPadWhiteHotspots{{
        {Key::L, 0.1900f, 0.0400f, 0.0400f, "ZL"},
        {Key::R, 0.8100f, 0.0400f, 0.0400f, "ZR"},
        // D-pad: on the arms of the cross, like on the Saturn Control Pad
        {Key::Up, 0.2244f, 0.3327f, 0.032f, "Cima"},
        {Key::Down, 0.2244f, 0.5660f, 0.032f, "Baixo"},
        {Key::Left, 0.1544f, 0.4493f, 0.032f, "Esquerda"},
        {Key::Right, 0.2933f, 0.4493f, 0.032f, "Direita"},
        {Key::Start, 0.4966f, 0.5205f, 0.035f, "Start"},
        {Key::X, 0.6719f, 0.4353f, 0.036f, "X"},
        {Key::Y, 0.7514f, 0.3427f, 0.036f, "Y"},
        {Key::Z, 0.8410f, 0.2737f, 0.036f, "Z"},
        {Key::A, 0.7095f, 0.6045f, 0.036f, "A"},
        {Key::B, 0.7972f, 0.5043f, 0.036f, "B"},
        {Key::C, 0.9004f, 0.4429f, 0.036f, "C"},
    }};

    // color: 0 = black, 1 = white, 2 = gray (Saturn Control Pad only)
    std::span<const Hotspot> HotspotsFor(ControlPadConfigView::PadKind kind, int color) {
        const bool white = color == 1;
        switch (kind) {
        case ControlPadConfigView::PadKind::AnalogPad:
            return white ? std::span<const Hotspot>{kAnalogPadWhiteHotspots} : kAnalogPadHotspots;
        case ControlPadConfigView::PadKind::ProPad:
            return white ? std::span<const Hotspot>{kProPadWhiteHotspots} : kProPadHotspots;
        default:
            if (color == 2) {
                return kControlPadGrayHotspots;
            }
            return white ? std::span<const Hotspot>{kControlPadWhiteHotspots} : kControlPadHotspots;
        }
    }

    const char *PictureFor(ControlPadConfigView::PadKind kind, int color) {
        const bool white = color == 1;
        switch (kind) {
        case ControlPadConfigView::PadKind::AnalogPad:
            return white ? "images/controllers/saturn_3d_pad_white.png" : "images/controllers/saturn_3d_pad.png";
        case ControlPadConfigView::PadKind::ProPad:
            return white ? "images/controllers/saturn_pro_pad_white.png" : "images/controllers/saturn_pro_pad.png";
        default:
            if (color == 2) {
                return "images/controllers/saturn_pad_gray.png";
            }
            return white ? "images/controllers/saturn_pad_white.png" : "images/controllers/saturn_pad.png";
        }
    }

    // Choices of the Pro mirror lists, in the order stored in the settings
    constexpr const char *kProMirrorNames[] = {"Deslig.", "A", "B", "C", "X", "Y", "Z", "L", "R", "Start"};

} // namespace

ControlPadConfigView::PadBinds ControlPadConfigView::PadBinds::From(Settings::Input::Port::ControlPad::Binds &b) {
    PadBinds pb;
    pb.Set(PadKey::Up, b.up).Set(PadKey::Down, b.down).Set(PadKey::Left, b.left).Set(PadKey::Right, b.right);
    pb.Set(PadKey::Start, b.start).Set(PadKey::A, b.a).Set(PadKey::B, b.b).Set(PadKey::C, b.c);
    pb.Set(PadKey::X, b.x).Set(PadKey::Y, b.y).Set(PadKey::Z, b.z).Set(PadKey::L, b.l).Set(PadKey::R, b.r);
    pb.Set(PadKey::DPad, b.dpad);
    return pb;
}

ControlPadConfigView::PadBinds ControlPadConfigView::PadBinds::From(Settings::Input::Port::AnalogPad::Binds &b) {
    PadBinds pb;
    pb.Set(PadKey::Up, b.up).Set(PadKey::Down, b.down).Set(PadKey::Left, b.left).Set(PadKey::Right, b.right);
    pb.Set(PadKey::Start, b.start).Set(PadKey::A, b.a).Set(PadKey::B, b.b).Set(PadKey::C, b.c);
    pb.Set(PadKey::X, b.x).Set(PadKey::Y, b.y).Set(PadKey::Z, b.z).Set(PadKey::L, b.l).Set(PadKey::R, b.r);
    pb.Set(PadKey::DPad, b.dpad).Set(PadKey::Stick, b.analogStick).Set(PadKey::Mode, b.switchMode);
    return pb;
}

ControlPadConfigView::ControlPadConfigView(SharedContext &context)
    : SettingsViewBase(context)
    , m_inputCaptureWidget(context, m_unboundActionsWidget)
    , m_unboundActionsWidget(context) {
    // The Controles window shows one key and one button per controller in each field, so keep it that way
    m_inputCaptureWidget.SetOnePerDevice(true);
}

void ControlPadConfigView::LoadPicture(PadKind kind, int color) {
    Picture &m_picture = m_pictures[PictureIndex(kind, color)];
    m_picture.loaded = true;
    m_picture.failed = true;

    auto *graphics = m_context.serviceLocator.Get<services::GraphicsService>();
    if (graphics == nullptr) {
        return;
    }

    auto embedfs = cmrc::Ymir_sdl3_rc::get_filesystem();
    if (!embedfs.exists(PictureFor(kind, color))) {
        return;
    }
    cmrc::file file = embedfs.open(PictureFor(kind, color));

    int w = 0, h = 0, channels = 0;
    stbi_uc *pixels = stbi_load_from_memory((const stbi_uc *)file.begin(), (int)file.size(), &w, &h, &channels, 4);
    if (pixels == nullptr) {
        return;
    }
    auto data = std::make_shared<std::vector<uint8_t>>(pixels, pixels + (size_t)w * h * 4);
    stbi_image_free(pixels);

    // The setup function runs again whenever the graphics backend is recreated, so it keeps its own copy of the pixels
    auto result = graphics->CreateTexture(
        {
            .width = static_cast<uint32>(w),
            .height = static_cast<uint32>(h),
            .format = gfx::PixelFormat::R8G8B8A8_UNORM,
            .access = gfx::TextureAccess::Static,
            .filterMode = gfx::TextureFilterMode::Linear,
            .name = "[Visionmir] Controller picture",
        },
        [data, w, h](gfx::GUITextureHandle, bool, void *dst, size_t pitch) {
            auto *bytes = static_cast<uint8_t *>(dst);
            for (int y = 0; y < h; ++y) {
                std::memcpy(bytes + y * pitch, data->data() + (size_t)y * w * 4, (size_t)w * 4);
            }
        });
    if (!result) {
        return;
    }

    m_picture.texture = result.Value();
    m_picture.size = ImVec2((float)w, (float)h);
    m_picture.failed = false;
}

size_t ControlPadConfigView::SlotFor(const input::InputBind &bind, int device) {
    using Type = input::InputElement::Type;
    auto belongs = [&](const input::InputElement &element) {
        if (device < 0) {
            return element.IsKeyboard();
        }
        switch (element.type) {
        case Type::GamepadButton: return element.gamepadButton.id == static_cast<uint32>(device);
        case Type::GamepadAxis1D: return element.gamepadAxis1D.id == static_cast<uint32>(device);
        case Type::GamepadAxis2D: return element.gamepadAxis2D.id == static_cast<uint32>(device);
        default: return false;
        }
    };
    for (size_t i = 0; i < input::kNumBindsPerInput; i++) {
        if (belongs(bind.elements[i])) {
            return i;
        }
    }
    for (size_t i = 0; i < input::kNumBindsPerInput; i++) {
        if (bind.elements[i].type == Type::None) {
            return i;
        }
    }
    return input::kNumBindsPerInput - 1;
}

void ControlPadConfigView::RestoreDefaults(Settings::Input::Port::ControlPad::Binds &binds) {
    m_unboundActionsWidget.Capture(GetSettings().ResetBinds(binds, true));
    MakeDirty();
}

void ControlPadConfigView::ClearAll(Settings::Input::Port::ControlPad::Binds &binds) {
    m_unboundActionsWidget.Capture(GetSettings().ResetBinds(binds, false));
    MakeDirty();
}

void ControlPadConfigView::RestoreDefaults(Settings::Input::Port::AnalogPad::Binds &binds) {
    m_unboundActionsWidget.Capture(GetSettings().ResetBinds(binds, true));
    MakeDirty();
}

void ControlPadConfigView::ClearAll(Settings::Input::Port::AnalogPad::Binds &binds) {
    m_unboundActionsWidget.Capture(GetSettings().ResetBinds(binds, false));
    MakeDirty();
}

void ControlPadConfigView::UpdatePressedBinds(const PadBinds &pb, PadKind kind, int color, int device,
                                              const input::InputBind *home) {
    auto B = [&](PadKey k) -> input::InputBind & { return *pb.Get(k); };
    m_pressedBinds.clear();
    auto &inputContext = m_context.inputContext;

    // The keyboard is read straight from SDL: while this window has focus, key presses go to the interface, not to
    // the emulator. Gamepads always reach the input context.
    int numKeys = 0;
    const bool *keyStates = SDL_GetKeyboardState(&numKeys);

    auto elementHeld = [&](const input::InputElement &element) {
        using Type = input::InputElement::Type;
        // Only the chosen device plays as this player, so only its keys or buttons light up
        const bool isKeyboard = element.type == Type::KeyCombo;
        if ((device < 0) != isKeyboard) {
            return false;
        }
        if (device >= 0 && element.type == Type::GamepadButton &&
            element.gamepadButton.id != static_cast<uint32>(device)) {
            return false;
        }
        if (device >= 0 && element.type == Type::GamepadAxis1D &&
            element.gamepadAxis1D.id != static_cast<uint32>(device)) {
            return false;
        }
        switch (element.type) {
        case Type::KeyCombo: {
            if (element.keyCombo.key == input::KeyboardKey::None || keyStates == nullptr) {
                return false;
            }
            const SDL_Scancode scancode = input::KeyboardKeyToSDL3Scancode(element.keyCombo.key);
            return scancode > SDL_SCANCODE_UNKNOWN && scancode < numKeys && keyStates[scancode];
        }
        case Type::GamepadButton:
            return inputContext.IsPressed(element.gamepadButton.id, element.gamepadButton.button);
        case Type::GamepadAxis1D:
            return inputContext.GetAxis1D(element.gamepadAxis1D.id, element.gamepadAxis1D.axis) > 0.5f;
        default: return false;
        }
    };

    for (const Hotspot &spot : HotspotsFor(kind, color)) {
        const input::InputBind &bind = B(spot.key);
        if (std::any_of(bind.elements.begin(), bind.elements.end(), elementHeld)) {
            m_pressedBinds.insert(&bind);
        }
    }
    // The Home button isn't on the picture, but its field lights up too
    if (home != nullptr && std::any_of(home->elements.begin(), home->elements.end(), elementHeld)) {
        m_pressedBinds.insert(home);
    }

    // Sticks and D-pads bound to the analog D-pad action light up the matching directions, and moving the 3D pad's
    // analog stick lights the stick
    auto axisOf = [&](const input::InputElement &element, float &x, float &y) {
        if (element.type != input::InputElement::Type::GamepadAxis2D || device < 0 ||
            element.gamepadAxis2D.id != static_cast<uint32>(device)) {
            return false;
        }
        auto [ax, ay] = inputContext.GetAxis2D(element.gamepadAxis2D.id, element.gamepadAxis2D.axis);
        x = ax;
        y = ay;
        return true;
    };
    for (const input::InputElement &element : B(PadKey::DPad).elements) {
        float x = 0.0f, y = 0.0f;
        if (!axisOf(element, x, y)) {
            continue;
        }
        if (x < -0.5f) {
            m_pressedBinds.insert(&B(PadKey::Left));
        } else if (x > 0.5f) {
            m_pressedBinds.insert(&B(PadKey::Right));
        }
        if (y < -0.5f) {
            m_pressedBinds.insert(&B(PadKey::Up));
        } else if (y > 0.5f) {
            m_pressedBinds.insert(&B(PadKey::Down));
        }
    }
    if (input::InputBind *stick = pb.Get(PadKey::Stick)) {
        for (const input::InputElement &element : stick->elements) {
            float x = 0.0f, y = 0.0f;
            if (axisOf(element, x, y) && x * x + y * y > 0.25f) {
                m_pressedBinds.insert(stick);
            }
        }
    }
}

void ControlPadConfigView::Display(const PadBinds &pb, PadKind kind, int color, uint32 portIndex, int device,
                                   void *inputCtx, input::InputBind *home, ProUi *pro, bool showLeftStick) {
    auto B = [&](PadKey k) -> input::InputBind & { return *pb.Get(k); };
    const bool analogPad = kind == PadKind::AnalogPad;
    (void)portIndex;
    color = std::clamp(color, 0, 2);
    if (color == 2 && kind != PadKind::ControlPad) {
        color = 0; // gray exists only for the Saturn Control Pad
    }

    if (!m_pictures[PictureIndex(kind, color)].loaded) {
        LoadPicture(kind, color);
    }

    // Hover state is collected during the frame and applied on the next one
    m_hoveredBind = m_nextHoveredBind;
    m_nextHoveredBind = nullptr;
    UpdatePressedBinds(pb, kind, color, device, home);
    if (kind == PadKind::ProPad && pro != nullptr && pro->select != nullptr) {
        // ○ Select lights up too (same test as the other buttons)
        const input::InputBind *sel = pro->select;
        auto &ictx = m_context.inputContext;
        for (const auto &element : sel->elements) {
            using Type = input::InputElement::Type;
            bool held = false;
            if (element.type == Type::GamepadButton) {
                held = ictx.IsPressed(element.gamepadButton.id, element.gamepadButton.button);
            } else if (element.type == Type::KeyCombo) {
                held = ictx.IsPressed(element.keyCombo.key);
            } else if (element.type == Type::GamepadAxis1D) {
                held = ictx.GetAxis1D(element.gamepadAxis1D.id, element.gamepadAxis1D.axis) > 0.5f;
            }
            if (held) {
                m_pressedBinds.insert(sel);
                break;
            }
        }
    }

    // Pro page: the physical ⏮, ⏭ and ◀ buttons that are mirrored, and the fields that also hold them
    static constexpr const char *kKeyNames[] = {"Cima", "Baixo", "Esquerda", "Direita", "Start", "A", "B", "C",
                                                "X",    "Y",     "Z",        "L",       "R",     "Direcional",
                                                "Stick", "Modo"};
    std::array<std::string, 3> mirrorConflicts{};
    m_conflictBinds.clear();
    if (kind == PadKind::ProPad && pro != nullptr && device >= 0) {
        const input::GamepadButton physical[3] = {input::GamepadButton::LeftBumper, input::GamepadButton::RightBumper,
                                                  input::GamepadButton::Back};
        for (int k = 0; k < 0; ++k) { // the mirrors were removed
            if (pro->cfg.mirror[k] <= 0) {
                continue;
            }
            const input::InputElement element{static_cast<uint32>(device), physical[k]};
            auto check = [&](input::InputBind *bind, const char *name) {
                if (bind == nullptr) {
                    return;
                }
                for (const auto &e : bind->elements) {
                    if (e == element) {
                        m_conflictBinds.insert(bind);
                        if (!mirrorConflicts[k].empty()) {
                            mirrorConflicts[k] += ", ";
                        }
                        mirrorConflicts[k] += name;
                        break;
                    }
                }
            };
            for (size_t key = 0; key < static_cast<size_t>(PadKey::Count); ++key) {
                check(pb.binds[key], kKeyNames[key]);
            }
            check(home, "Home");
        }
    }

    // Layout of the Controles window: framed boxes on both sides of the picture, each button with its name above
    const float fontSize = ImGui::GetFontSize();
    const float gap = fontSize * 0.75f;
    const float availWidth = ImGui::GetContentRegionAvail().x;
    // Small fields, about the size of a regular ImGui button
    const float cellWidth = std::floor(std::clamp(availWidth * 0.09f, fontSize * 5.8f, fontSize * 7.0f));
    const float boxPadding = fontSize * 0.6f;
    const float sideWidth = cellWidth * 2.0f + gap + boxPadding * 2.0f;
    // Face buttons in the arc of the controller: Y on top, X and Z, A and C, then B at the bottom
    const float faceInnerWidth = cellWidth * 2.0f + gap * 3.0f;
    const float faceSideWidth = faceInnerWidth + boxPadding * 2.0f;
    const float centerWidth = std::max(fontSize * 12.0f, availWidth - sideWidth - faceSideWidth - gap * 2.0f);

    // A cell: the button name centered above a bind button
    auto cell = [&](const char *label, input::InputBind &bind, bool gamepadOnly = false, void *ctx = nullptr) {
        void *const bindCtx = ctx != nullptr ? ctx : inputCtx;
        ImGui::BeginGroup();
        const bool pressed = m_pressedBinds.contains(&bind);
        const bool highlighted = m_hoveredBind == &bind || pressed;
        const float textWidth = ImGui::CalcTextSize(label).x;
        const float cellX = ImGui::GetCursorPosX();
        ImGui::SetCursorPosX(cellX + std::max(0.0f, (cellWidth - textWidth) * 0.5f));
        ImGui::PushStyleColor(ImGuiCol_Text, highlighted ? kColLabelActive : kColLabel);
        ImGui::TextUnformatted(label);
        ImGui::PopStyleColor();
        ImGui::SetCursorPosX(cellX);
        if (gamepadOnly && device < 0) {
            // Analog inputs can't come from the keyboard
            ImGui::BeginDisabled();
            ImGui::PushStyleVar(ImGuiStyleVar_FramePadding, ImVec2(ImGui::GetStyle().FramePadding.x, 1.0f));
            ImGui::Button(fmt::format("—##kb_only_{}", bind.action.id).c_str(), ImVec2(cellWidth, 0));
            ImGui::PopStyleVar();
            ImGui::EndDisabled();
            ImGui::SetItemTooltip(TR("Só para controle. Escolha um controle em Dispositivo."));
        } else {
            const bool conflict = m_conflictBinds.contains(&bind);
            if (highlighted) {
                ImGui::PushStyleColor(ImGuiCol_Border, ImGui::ColorConvertU32ToFloat4(pressed ? kColPressed : kColAccent));
                ImGui::PushStyleVar(ImGuiStyleVar_FrameBorderSize, 2.0f);
            } else if (conflict) {
                // This button is also mirrored in Pro mode: the mirror wins while Pro mode is on
                ImGui::PushStyleColor(ImGuiCol_Border, ImVec4(0.95f, 0.71f, 0.27f, 1.0f));
                ImGui::PushStyleVar(ImGuiStyleVar_FrameBorderSize, 1.5f);
            }
            ImGui::PushStyleVar(ImGuiStyleVar_FramePadding, ImVec2(ImGui::GetStyle().FramePadding.x, 1.0f));
            m_inputCaptureWidget.DrawInputBindButton(bind, SlotFor(bind, device), bindCtx, cellWidth);
            ImGui::PopStyleVar();
            if (ImGui::IsItemHovered()) {
                m_nextHoveredBind = &bind;
            }
            if (conflict) {
                ImGui::SetItemTooltip("%s %s", ICON_MS_WARNING,
                                      TR("Este botão também é usado por outra função do modo Pro.\n"
                                         "Com o modo Pro ativado, vale a função do modo Pro."));
            }
            if (highlighted || conflict) {
                ImGui::PopStyleVar();
                ImGui::PopStyleColor();
            }
        }
        ImGui::EndGroup();
    };

    // A framed box with a centered title; its content is drawn by fn
    auto box = [&](const char *title, float width, auto &&fn) {
        ImDrawList *drawList = ImGui::GetWindowDrawList();
        const ImVec2 start = ImGui::GetCursorScreenPos();
        ImGui::BeginGroup();
        const float titleWidth = ImGui::CalcTextSize(title).x;
        ImGui::SetCursorScreenPos(ImVec2(start.x + std::max(0.0f, (width - titleWidth) * 0.5f), start.y));
        ImGui::PushStyleColor(ImGuiCol_Text, kColSection);
        ImGui::TextUnformatted(title);
        ImGui::PopStyleColor();
        const float frameTop = ImGui::GetCursorScreenPos().y + fontSize * 0.2f;
        ImGui::SetCursorScreenPos(ImVec2(start.x + boxPadding, frameTop + boxPadding * 0.6f));
        ImGui::BeginGroup();
        fn();
        ImGui::EndGroup();
        const float bottom = ImGui::GetItemRectMax().y + boxPadding;
        ImGui::SetCursorScreenPos(ImVec2(start.x, bottom));
        ImGui::Dummy(ImVec2(width, 0));
        ImGui::EndGroup();
        drawList->AddRect(ImVec2(start.x, frameTop), ImVec2(start.x + width, bottom), PadCol().frame,
                          fontSize * 0.25f);
    };

    // Moves the cursor so the next item of the given width is centered in a span starting at x
    auto centerIn = [](float spanX, float spanWidth, float itemWidth) {
        ImGui::SetCursorPosX(spanX + std::max(0.0f, std::floor((spanWidth - itemWidth) * 0.5f)));
    };
    const float innerWidth = cellWidth * 2.0f + gap;

    // ---- Left column: the D-pad as a cross, then the analog D-pad -------------------------------------------------
    ImGui::BeginGroup();
    box("Direcional", sideWidth, [&] {
        const float x = ImGui::GetCursorPosX();
        centerIn(x, innerWidth, cellWidth);
        cell("Cima", B(PadKey::Up));
        ImGui::SetCursorPosX(x);
        cell("Esquerda", B(PadKey::Left));
        ImGui::SameLine(0.0f, gap);
        cell("Direita", B(PadKey::Right));
        centerIn(x, innerWidth, cellWidth);
        cell("Baixo", B(PadKey::Down));
    });
    ImGui::Dummy(ImVec2(0, gap * 0.5f));
    box(TR("Analógico"), sideWidth, [&] {
        if (analogPad) {
            // The 3D pad: its analog stick, and the D-pad as analog input
            cell("Stick", B(PadKey::Stick), true);
            ImGui::SetItemTooltip(TR("A alavanca 3D do controle."));
            ImGui::SameLine(0.0f, gap);
            cell("Direcional", B(PadKey::DPad), true);
        } else {
            const float x = ImGui::GetCursorPosX();
            centerIn(x, innerWidth, cellWidth);
            cell("Direcional", B(PadKey::DPad), true);
        }
    });
    if (pro != nullptr) {
        ImGui::Dummy(ImVec2(0, gap * 0.5f));
        box("Modo Pro-Controller", sideWidth, [&] {
            if (!pro->usable) {
                ImGui::BeginDisabled();
            }
            if (ImGui::Checkbox(TR("Usar Pro Controller"), &pro->cfg.enabled)) {
                MakeDirty();
                m_context.EnqueueEvent(events::gui::RebindInputs());
            }
            if (!pro->usable) {
                ImGui::EndDisabled();
                ImGui::SetItemTooltip(TR("Escolha um controle em Dispositivo para usar o modo Pro."));
            } else {
                ImGui::SetItemTooltip("%s", TR("Para controles modernos: com esta caixa marcada, os botões Home e Select "
                                               "fazem o que estiver escolhido nas listas."));
            }
            // One short line saying what the box does
            ImGui::PushTextWrapPos(ImGui::GetCursorPosX() + innerWidth);
            ImGui::PushStyleColor(ImGuiCol_Text, kColLabel);
            ImGui::TextUnformatted(pro->cfg.enabled ? TR("Home e Select usam as funções escolhidas.")
                                                    : TR("O controle funciona no modo normal."));
            ImGui::PopStyleColor();
            ImGui::PopTextWrapPos();
        });
    }
    if (m_leftExtra) {
        // Options from the window (e.g. "Usar analógico como direcional"), under the boxes
        ImGui::Dummy(ImVec2(0, gap * 0.5f));
        m_leftExtra(sideWidth);
        m_leftExtra = nullptr;
    }
    ImGui::EndGroup();
    m_sideHeight = ImGui::GetItemRectSize().y;
    m_leftBottom = ImGui::GetItemRectMax().y;

    // Pro mirror list: a label above, the list, and a warning when the physical button is also in a field
    auto mirrorCombo = [&](const char *label, const char *id, int &value, const std::string &conflicts) {
        ImGui::BeginGroup();
        const float cx = ImGui::GetCursorPosX();
        centerIn(cx, cellWidth, ImGui::CalcTextSize(label).x);
        ImGui::PushStyleColor(ImGuiCol_Text, kColLabel);
        ImGui::TextUnformatted(label);
        ImGui::PopStyleColor();
        ImGui::SetCursorPosX(cx);
        ImGui::SetNextItemWidth(cellWidth);
        ImGui::PushStyleVar(ImGuiStyleVar_FramePadding, ImVec2(ImGui::GetStyle().FramePadding.x, 1.0f));
        value = std::clamp(value, 0, 9);
        if (ImGui::BeginCombo(id, kProMirrorNames[value])) {
            for (int n = 0; n < 10; ++n) {
                if (ImGui::Selectable(kProMirrorNames[n], n == value)) {
                    value = n;
                    MakeDirty();
                    m_context.EnqueueEvent(events::gui::RebindInputs());
                }
            }
            ImGui::EndCombo();
        }
        ImGui::PopStyleVar();
        ImGui::SetItemTooltip(TR("Com o modo Pro ativado, este botão faz o mesmo que o botão escolhido do\n"
                              "Saturn. \"Deslig.\" deixa ele sem função."));
        if (!conflicts.empty()) {
            ImGui::PushTextWrapPos(cx + cellWidth);
            ImGui::TextColored(ImVec4(0.95f, 0.71f, 0.27f, 1.0f), "%s %s", ICON_MS_WARNING,
                               fmt::format(fmt::runtime(TR("também está no {}")), conflicts).c_str());
            ImGui::PopTextWrapPos();
        }
        ImGui::EndGroup();
    };

    // ---- Center: L and R over the shoulders, the picture, then Start (and Home for player 1) under it --------------
    ImGui::SameLine(0.0f, gap);
    ImGui::BeginGroup();
    {
        const float x = ImGui::GetCursorPosX();
        if (kind == PadKind::ProPad && pro != nullptr) {
            // ZL ... ZR: on modern controllers the Saturn's L and R go on the back triggers (the mirrors are gone)
            ImGui::SetCursorPosX(x + centerWidth * 0.08f);
            cell("ZL", B(PadKey::L));
            ImGui::SameLine();
            ImGui::SetCursorPosX(x + centerWidth * 0.92f - cellWidth);
            cell("ZR", B(PadKey::R));
        } else {
            ImGui::SetCursorPosX(x + centerWidth * 0.08f);
            cell("L", B(PadKey::L));
            // SetCursorPosX, not SameLine(offset): inside a group SameLine adds the group's indent a second time
            ImGui::SameLine();
            ImGui::SetCursorPosX(x + centerWidth * 0.92f - cellWidth);
            cell("R", B(PadKey::R));
        }
        m_pictureHome = kind == PadKind::ProPad ? home : nullptr; // ◀ on the picture is the Home button
        m_pictureSelect = kind == PadKind::ProPad && pro != nullptr ? pro->select : nullptr; // ○ is Select
        DrawPicture(pb, kind, color, inputCtx, device, centerWidth);
        const bool proRow = kind == PadKind::ProPad && pro != nullptr;
        if (proRow) {
            // Modern controller: the "Botões do meio" box under the picture: Start, then ◀ Home (player 1) under it.
            // The ◀ button used to be a mirror; now it's the Home button. The "Analógicos" box goes in the right
            // column, under "Botões".
            const float middleWidth = cellWidth * 2.0f + gap + boxPadding * 2.0f;
            ImGui::Dummy(ImVec2(0, fontSize * 0.25f));
            centerIn(x, centerWidth, middleWidth);
            box(TR("Botões do meio"), middleWidth, [&] {
                // ◀ Home   ○ Select
                //     Start
                const float bx = ImGui::GetCursorPosX();
                input::InputBind *select = pro->select;
                // The button field, then the "Função" list under it
                auto functionCombo = [&](const char *id, int *function) {
                    static constexpr const char *kFunctions[] = {
                        "Deslig.",    "Home (volta para biblioteca)", "Save State",    "Load State",
                        "Screenshot", "Reset",                        "Aumentar vol.", "Diminuir vol.",
                    };
                    ImGui::PushStyleColor(ImGuiCol_Text, kColLabel);
                    const char *label = TR("Função");
                    const float labelW = ImGui::CalcTextSize(label).x;
                    ImGui::SetCursorPosX(ImGui::GetCursorPosX() + (cellWidth - labelW) * 0.5f);
                    ImGui::TextUnformatted(label);
                    ImGui::PopStyleColor();
                    ImGui::SetNextItemWidth(cellWidth);
                    const int current = std::clamp(*function, 0, 7);
                    if (ImGui::BeginCombo(id, TR(kFunctions[current]))) {
                        for (int n = 0; n < 8; ++n) {
                            if (ImGui::Selectable(TR(kFunctions[n]), n == current)) {
                                *function = n;
                                MakeDirty();
                            }
                        }
                        ImGui::EndCombo();
                    }
                };
                if (home != nullptr || select != nullptr) {
                    const int count = (home != nullptr ? 1 : 0) + (select != nullptr ? 1 : 0);
                    centerIn(bx, innerWidth, cellWidth * count + gap * (count - 1));
                    if (home != nullptr) {
                        ImGui::BeginGroup();
                        cell(ICON_MS_ARROW_LEFT " Home", *home, false, &m_homeCaptureTag);
                        if (pro->homeFunction != nullptr) {
                            functionCombo("##home_function", pro->homeFunction);
                        }
                        ImGui::EndGroup();
                        if (select != nullptr) {
                            ImGui::SameLine(0.0f, gap);
                        }
                    }
                    if (select != nullptr) {
                        ImGui::BeginGroup();
                        cell(ICON_MS_RADIO_BUTTON_UNCHECKED " Select", *select, false, &m_selectCaptureTag);
                        if (pro->selectFunction != nullptr) {
                            functionCombo("##select_function", pro->selectFunction);
                        }
                        ImGui::EndGroup();
                    }
                }
                centerIn(bx, innerWidth, cellWidth);
                cell("Start", B(PadKey::Start));
            });
        } else {
            // Start, then the 3D pad's mode switch and the Home button (player 1), side by side under the picture
            const int count = 1 + (analogPad ? 1 : 0) + (home != nullptr ? 1 : 0);
            centerIn(x, centerWidth, cellWidth * count + gap * (count - 1));
            cell("Start", B(PadKey::Start));
            if (analogPad) {
                ImGui::SameLine(0.0f, gap);
                cell("Modo (A/D)", B(PadKey::Mode));
                ImGui::SetItemTooltip(TR("Faz o papel da chave seletora do controle: alterna entre o modo digital\n"
                                      "(direcional) e o analógico (alavanca 3D), para jogos que não leem o analógico."));
            }
            if (home != nullptr) {
                ImGui::SameLine(0.0f, gap);
                cell("Home", *home, false, &m_homeCaptureTag);
                ImGui::SetItemTooltip(TR("Fecha o jogo e volta para a lista de jogos."));
            }
        }
        // Visionmir: Padrão and Limpar under Start/Home (not on the Pro page: they go in the right column there)
        if (m_buttonsExtra && !proRow) {
            ImGui::Dummy(ImVec2(0, gap));
            ImGui::SetCursorPosX(x);
            m_buttonsExtra(centerWidth);
            m_buttonsExtra = nullptr;
        }
    }
    ImGui::EndGroup();

    // ---- Right column: face buttons as on the controller, X Y Z over A B C -----------------------------------------
    ImGui::SameLine(0.0f, gap);
    ImGui::BeginGroup();
    box(TR("Botões"), faceSideWidth, [&] {
        const float x = ImGui::GetCursorPosX();
        const float rightX = x + faceInnerWidth - cellWidth;
        centerIn(x, faceInnerWidth, cellWidth);
        cell("Y", B(PadKey::Y));
        ImGui::SetCursorPosX(x);
        cell("X", B(PadKey::X));
        ImGui::SameLine();
        ImGui::SetCursorPosX(rightX);
        cell("Z", B(PadKey::Z));
        ImGui::SetCursorPosX(x);
        cell("A", B(PadKey::A));
        ImGui::SameLine();
        ImGui::SetCursorPosX(rightX);
        cell("C", B(PadKey::C));
        centerIn(x, faceInnerWidth, cellWidth);
        cell("B", B(PadKey::B));
    });
    if (kind == PadKind::ProPad && pro != nullptr) {
        // Both sticks of the modern controller, moving live, with the dead zone in the middle
        ImGui::Dummy(ImVec2(0, gap * 0.5f));
        box(TR("Analógicos"), faceSideWidth, [&] {
            const float sx = ImGui::GetCursorPosX();
            const float stickSize = std::floor(std::min(fontSize * 5.5f, (faceInnerWidth - gap) * 0.5f));
            centerIn(sx, faceInnerWidth, stickSize * 2.0f + gap);
            // The D-pad only moves the left stick's dot while the stick plays as the D-pad ("Usar analógico como
            // direcional"); unchecked, the stick is free (for emulator shortcuts)
            DrawStickBox("Esquerdo", device, false, stickSize, showLeftStick ? &pb : nullptr);
            ImGui::SameLine(0.0f, gap);
            DrawStickBox("Direito", device, true, stickSize);
            const char *dz = "zona morta";
            centerIn(sx, faceInnerWidth, ImGui::CalcTextSize(dz).x);
            ImGui::TextColored(ImVec4(0.95f, 0.71f, 0.27f, 0.8f), "%s", dz);
        });
    }
    if (showLeftStick && kind == PadKind::ControlPad) {
        // The left stick plays as the D-pad: show it moving (the D-pad moves the dot too)
        const float boxSize = std::floor(fontSize * 5.5f);
        ImGui::Dummy(ImVec2(0, gap));
        const float x = ImGui::GetCursorPosX();
        centerIn(x, faceSideWidth, boxSize);
        DrawStickBox(TR("Analógico esq."), device, false, boxSize, &pb);
    }
    if (m_buttonsExtra) {
        // Pro page: Padrão and Limpar under the Analógicos box
        ImGui::Dummy(ImVec2(0, gap));
        m_buttonsExtra(faceSideWidth);
        m_buttonsExtra = nullptr;
    }
    ImGui::EndGroup();

    m_unboundActionsWidget.Display();
    m_inputCaptureWidget.DrawCapturePopup();
}

void ControlPadConfigView::DrawStickBox(const char *label, int device, bool rightStick, float size,
                                        const PadBinds *dirs) {
    auto &settings = GetSettings();
    const float deadzone = rightStick ? settings.input.gamepad.rsDeadzone : settings.input.gamepad.lsDeadzone;
    float x = 0.0f;
    float y = 0.0f;
    if (device >= 0) {
        auto [ax, ay] = m_context.inputContext.GetAxis2D(
            static_cast<uint32>(device), rightStick ? input::GamepadAxis2D::RightStick : input::GamepadAxis2D::LeftStick);
        x = std::clamp(ax, -1.0f, 1.0f);
        y = std::clamp(ay, -1.0f, 1.0f);
    }
    // While the stick rests, the D-pad directions held (keyboard or controller) move the dot
    if (dirs != nullptr && x * x + y * y <= deadzone * deadzone) {
        auto held = [&](PadKey key) { return m_pressedBinds.contains(dirs->Get(key)); };
        const float dx = (held(PadKey::Right) ? 1.0f : 0.0f) - (held(PadKey::Left) ? 1.0f : 0.0f);
        const float dy = (held(PadKey::Down) ? 1.0f : 0.0f) - (held(PadKey::Up) ? 1.0f : 0.0f);
        if (dx != 0.0f || dy != 0.0f) {
            const float scale = (dx != 0.0f && dy != 0.0f) ? 0.7071f : 1.0f;
            x = dx * scale;
            y = dy * scale;
        }
    }

    ImGui::BeginGroup();
    const float labelWidth = ImGui::CalcTextSize(label).x;
    const float startX = ImGui::GetCursorPosX();
    ImGui::SetCursorPosX(startX + std::max(0.0f, (size - labelWidth) * 0.5f));
    ImGui::PushStyleColor(ImGuiCol_Text, kColLabel);
    ImGui::TextUnformatted(label);
    ImGui::PopStyleColor();
    ImGui::SetCursorPosX(startX);

    const ImVec2 p0 = ImGui::GetCursorScreenPos();
    const ImVec2 p1(p0.x + size, p0.y + size);
    const ImVec2 c((p0.x + p1.x) * 0.5f, (p0.y + p1.y) * 0.5f);
    const float r = size * 0.5f - 5.0f;
    ImDrawList *dl = ImGui::GetWindowDrawList();
    const ImU32 gridColor = PadCol().stickGrid;
    dl->AddRectFilled(p0, p1, PadCol().stickBg, 4.0f);
    dl->AddRect(p0, p1, PadCol().stickBorder, 4.0f);
    dl->AddCircle(c, r, gridColor, 48);
    dl->AddLine(ImVec2(c.x, p0.y + 4), ImVec2(c.x, p1.y - 4), gridColor);
    dl->AddLine(ImVec2(p0.x + 4, c.y), ImVec2(p1.x - 4, c.y), gridColor);
    // Dead zone
    dl->AddCircleFilled(c, std::max(1.0f, r * deadzone), IM_COL32(0xF2, 0xB5, 0x44, 40), 32);
    dl->AddCircle(c, std::max(1.0f, r * deadzone), IM_COL32(0xF2, 0xB5, 0x44, 150), 32);
    // Stick position: green once it leaves the dead zone
    const bool moving = x * x + y * y > deadzone * deadzone;
    const ImU32 dot = moving ? kColPressed : PadCol().stickDot;
    const ImVec2 pos(c.x + x * r, c.y + y * r);
    dl->AddLine(c, pos, (dot & 0x00FFFFFF) | 0x99000000, 1.5f);
    dl->AddCircleFilled(pos, 4.5f, dot);
    ImGui::Dummy(ImVec2(size, size));

    // The values in a smaller font, so they fit under the box
    const std::string values = fmt::format("{:+.2f}, {:+.2f}", x, y);
    ImGui::PushFont(nullptr, ImGui::GetStyle().FontSizeBase * 0.8f);
    ImGui::SetCursorPosX(startX + std::max(0.0f, (size - ImGui::CalcTextSize(values.c_str()).x) * 0.5f));
    ImGui::TextDisabled("%s", values.c_str());
    ImGui::PopFont();
    ImGui::EndGroup();
}

void ControlPadConfigView::DrawPicture(const PadBinds &pb, PadKind kind, int color, void *inputCtx, int device,
                                       float width) {
    const Picture &m_picture = m_pictures[PictureIndex(kind, color)];
    auto *graphics = m_context.serviceLocator.Get<services::GraphicsService>();
    if (m_picture.failed || graphics == nullptr) {
        ImGui::BeginGroup();
        ImGui::Dummy(ImVec2(width, ImGui::GetFontSize() * 2.0f));
        ImGui::TextDisabled(TR("(imagem do controle indisponível)"));
        ImGui::EndGroup();
        return;
    }

    // As big as the center column allows, like in the mockup. Leave room under it for the Start row and for the options
    // and buttons at the bottom of the tab.
    const float fontSize = ImGui::GetFontSize();
    float drawWidth = std::min(width, fontSize * 28.0f);
    const float aspect = m_picture.size.y / m_picture.size.x;
    // The Pro page has the "Botões do meio" box under it
    const float reserve = fontSize * (kind == PadKind::ProPad ? 9.5f : 8.5f);
    const float maxHeight = std::max(fontSize * 8.0f, ImGui::GetContentRegionAvail().y - reserve);
    if (drawWidth * aspect > maxHeight) {
        drawWidth = std::floor(maxHeight / aspect);
    }
    const float height = std::floor(drawWidth * aspect);

    ImGui::BeginGroup();
    const ImVec2 groupPos = ImGui::GetCursorScreenPos();
    const ImVec2 pos(groupPos.x + std::floor((width - drawWidth) * 0.5f), groupPos.y);
    ImGui::Dummy(ImVec2(width, height));
    ImGui::SetCursorScreenPos(pos);
    ImGui::InvisibleButton("##pad_picture", ImVec2(drawWidth, height));
    const bool pictureHovered = ImGui::IsItemHovered();
    ImGui::EndGroup();

    ImDrawList *drawList = ImGui::GetWindowDrawList();
    drawList->AddImage(graphics->GetImGuiTextureID(m_picture.texture), pos, ImVec2(pos.x + drawWidth, pos.y + height));

    const ImVec2 mouse = ImGui::GetMousePos();
    for (const Hotspot &spot : HotspotsFor(kind, color)) {
        input::InputBind &bind = *pb.Get(spot.key);
        const ImVec2 center(pos.x + spot.x * drawWidth, pos.y + spot.y * height);
        const float radius = spot.radius * drawWidth;

        const float dx = mouse.x - center.x;
        const float dy = mouse.y - center.y;
        const bool spotHovered = pictureHovered && dx * dx + dy * dy <= radius * radius;
        const size_t slot = SlotFor(bind, device);

        if (spotHovered) {
            m_nextHoveredBind = &bind;
            std::string current = input::ToHumanString(bind.elements[slot]);
            if (current.empty()) {
                current = TR("não definido");
            }
            ImGui::SetTooltip(TR("%s: %s\nClique para mapear, botão direito para apagar"), TR(spot.name), current.c_str());
            if (ImGui::IsMouseClicked(ImGuiMouseButton_Left)) {
                m_inputCaptureWidget.BeginCapture(bind, slot, inputCtx);
            } else if (ImGui::IsMouseClicked(ImGuiMouseButton_Right)) {
                m_context.inputContext.CancelCapture();
                bind.elements[slot] = {};
                m_context.EnqueueEvent(events::gui::RebindInputs());
                MakeDirty();
            }
        }

        if (m_pressedBinds.contains(&bind)) {
            // The key or button is held: light the button on the picture
            drawList->AddCircleFilled(center, radius, kColPressedFill);
            drawList->AddCircle(center, radius, kColPressed, 0, std::max(2.5f, drawWidth * 0.005f));
        } else if (m_hoveredBind == &bind || spotHovered) {
            drawList->AddCircleFilled(center, radius, kColAccentFill);
            drawList->AddCircle(center, radius, kColAccent, 0, std::max(2.0f, drawWidth * 0.004f));
        } else if (pictureHovered) {
            // While the mouse is over the picture, show faintly which buttons can be clicked
            drawList->AddCircle(center, radius, kColHint, 0, 1.0f);
        }
    }

    // Pro controller: ◀ on the picture is the Home button and ○ is Select (player 1)
    auto smallSpot = [&](input::InputBind *bindPtr, float fx, float fyBlack, float fyWhite, const char *name) {
        if (kind != PadKind::ProPad || bindPtr == nullptr) {
            return;
        }
        input::InputBind &bind = *bindPtr;
        const bool white = color == 1;
        const ImVec2 center(pos.x + fx * drawWidth, pos.y + (white ? fyWhite : fyBlack) * height);
        const float radius = 0.026f * drawWidth;
        const float dx = mouse.x - center.x;
        const float dy = mouse.y - center.y;
        const bool spotHovered = pictureHovered && dx * dx + dy * dy <= radius * radius;
        const size_t slot = SlotFor(bind, device);
        if (spotHovered) {
            m_nextHoveredBind = &bind;
            std::string current = input::ToHumanString(bind.elements[slot]);
            if (current.empty()) {
                current = TR("não definido");
            }
            ImGui::SetTooltip(TR("%s: %s\nClique para mapear, botão direito para apagar"), name, current.c_str());
            if (ImGui::IsMouseClicked(ImGuiMouseButton_Left)) {
                m_inputCaptureWidget.BeginCapture(bind, slot, inputCtx);
            } else if (ImGui::IsMouseClicked(ImGuiMouseButton_Right)) {
                m_context.inputContext.CancelCapture();
                bind.elements[slot] = {};
                m_context.EnqueueEvent(events::gui::RebindInputs());
                MakeDirty();
            }
        }
        if (m_pressedBinds.contains(&bind)) {
            drawList->AddCircleFilled(center, radius, kColPressedFill);
            drawList->AddCircle(center, radius, kColPressed, 0, std::max(2.5f, drawWidth * 0.005f));
        } else if (m_hoveredBind == &bind || spotHovered) {
            drawList->AddCircleFilled(center, radius, kColAccentFill);
            drawList->AddCircle(center, radius, kColAccent, 0, std::max(2.0f, drawWidth * 0.004f));
        } else if (pictureHovered) {
            drawList->AddCircle(center, radius, kColHint, 0, 1.0f);
        }
    };
    smallSpot(m_pictureHome, 0.4422f, 0.3861f, 0.3890f, "Home");
    smallSpot(m_pictureSelect, 0.5522f, 0.3861f, 0.3890f, "Select");
}

} // namespace app::ui
