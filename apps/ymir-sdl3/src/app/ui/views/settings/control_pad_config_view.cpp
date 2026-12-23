#include "control_pad_config_view.hpp"

#include <app/events/gui_event_factory.hpp>
#include <app/imgui_data.hpp>
#include <app/services/graphics_service.hpp>
#include <app/input/input_backend_sdl3.hpp>

#include <SDL3/SDL_keyboard.h>

#include <cmrc/cmrc.hpp>
#include <stb_image.h>

#include <algorithm>
#include <array>
#include <cmath>
#include <cstring>
#include <memory>
#include <vector>

CMRC_DECLARE(Ymir_sdl3_rc);

namespace app::ui {

namespace {

    constexpr ImU32 kColAccent = IM_COL32(0x3D, 0x7B, 0xFF, 255);
    constexpr ImU32 kColAccentFill = IM_COL32(0x3D, 0x7B, 0xFF, 70);
    constexpr ImU32 kColHint = IM_COL32(255, 255, 255, 40);
    constexpr ImU32 kColPressed = IM_COL32(0x3F, 0xCF, 0x8E, 255);
    constexpr ImU32 kColPressedFill = IM_COL32(0x3F, 0xCF, 0x8E, 110);
    constexpr ImVec4 kColLabel{0.79f, 0.82f, 0.90f, 1.0f};
    constexpr ImVec4 kColLabelActive{0.56f, 0.69f, 1.0f, 1.0f};
    constexpr ImVec4 kColSection{0.60f, 0.64f, 0.74f, 1.0f};

    // Where each button is on the picture, as fractions of its width and height, and the hotspot radius as a fraction
    // of the picture width. L and R are on the top edge of the controller, so they get a spot near the shoulders.
    struct Hotspot {
        input::InputBind Settings::Input::Port::ControlPad::Binds::*bind;
        float x, y, radius;
        const char *name;
    };
    using Binds = Settings::Input::Port::ControlPad::Binds;
    constexpr std::array<Hotspot, 13> kHotspots{{
        {&Binds::up, 0.2431f, 0.3564f, 0.032f, "Cima"},
        {&Binds::down, 0.2431f, 0.5773f, 0.032f, "Baixo"},
        {&Binds::left, 0.1686f, 0.4669f, 0.032f, "Esquerda"},
        {&Binds::right, 0.3183f, 0.4669f, 0.032f, "Direita"},
        {&Binds::start, 0.4882f, 0.6084f, 0.034f, "Start"},
        {&Binds::x, 0.6242f, 0.4639f, 0.034f, "X"},
        {&Binds::y, 0.6915f, 0.3865f, 0.034f, "Y"},
        {&Binds::z, 0.7895f, 0.3514f, 0.034f, "Z"},
        {&Binds::a, 0.6484f, 0.6295f, 0.038f, "A"},
        {&Binds::b, 0.7386f, 0.5492f, 0.038f, "B"},
        {&Binds::c, 0.8510f, 0.4970f, 0.038f, "C"},
        {&Binds::l, 0.2092f, 0.2008f, 0.034f, "L"},
        {&Binds::r, 0.7876f, 0.2008f, 0.034f, "R"},
    }};

} // namespace

ControlPadConfigView::ControlPadConfigView(SharedContext &context)
    : SettingsViewBase(context)
    , m_inputCaptureWidget(context, m_unboundActionsWidget)
    , m_unboundActionsWidget(context) {
    // The Controles window shows one key and one button per controller in each field, so keep it that way
    m_inputCaptureWidget.SetOnePerDevice(true);
}

void ControlPadConfigView::LoadPicture() {
    m_picture.loaded = true;
    m_picture.failed = true;

    auto *graphics = m_context.serviceLocator.Get<services::GraphicsService>();
    if (graphics == nullptr) {
        return;
    }

    auto embedfs = cmrc::Ymir_sdl3_rc::get_filesystem();
    if (!embedfs.exists("images/controllers/saturn_pad.png")) {
        return;
    }
    cmrc::file file = embedfs.open("images/controllers/saturn_pad.png");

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
            .name = "[Visionmir] Control pad picture",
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

void ControlPadConfigView::UpdatePressedBinds(Settings::Input::Port::ControlPad::Binds &binds, int device) {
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

    for (const Hotspot &spot : kHotspots) {
        const input::InputBind &bind = binds.*spot.bind;
        if (std::any_of(bind.elements.begin(), bind.elements.end(), elementHeld)) {
            m_pressedBinds.insert(&bind);
        }
    }

    // Sticks and D-pads bound to the analog D-pad action light up the matching directions
    for (const input::InputElement &element : binds.dpad.elements) {
        if (element.type != input::InputElement::Type::GamepadAxis2D || device < 0 ||
            element.gamepadAxis2D.id != static_cast<uint32>(device)) {
            continue;
        }
        auto [x, y] = inputContext.GetAxis2D(element.gamepadAxis2D.id, element.gamepadAxis2D.axis);
        if (x < -0.5f) {
            m_pressedBinds.insert(&binds.left);
        } else if (x > 0.5f) {
            m_pressedBinds.insert(&binds.right);
        }
        if (y < -0.5f) {
            m_pressedBinds.insert(&binds.up);
        } else if (y > 0.5f) {
            m_pressedBinds.insert(&binds.down);
        }
    }
}

void ControlPadConfigView::Display(Settings::Input::Port::ControlPad &controllerSettings, uint32 portIndex,
                                   int device, input::InputBind *home) {
    auto &binds = controllerSettings.binds;

    if (!m_picture.loaded) {
        LoadPicture();
    }

    // Hover state is collected during the frame and applied on the next one
    m_hoveredBind = m_nextHoveredBind;
    m_nextHoveredBind = nullptr;
    UpdatePressedBinds(binds, device);

    // Layout of the Controles window: framed boxes on both sides of the picture, each button with its name above
    const float fontSize = ImGui::GetFontSize();
    const float gap = fontSize * 0.75f;
    const float availWidth = ImGui::GetContentRegionAvail().x;
    const float cellWidth = std::max(fontSize * 6.0f, std::floor(availWidth * 0.105f));
    const float boxPadding = fontSize * 0.6f;
    const float sideWidth = cellWidth * 2.0f + gap + boxPadding * 2.0f;
    const float faceSideWidth = cellWidth * 3.0f + gap * 2.0f + boxPadding * 2.0f;
    const float centerWidth = std::max(fontSize * 12.0f, availWidth - sideWidth - faceSideWidth - gap * 2.0f);
    void *inputCtx = &m_context.controlPadInputs[portIndex];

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
            ImGui::Button(fmt::format("—##kb_only_{}", bind.action.id).c_str(), ImVec2(cellWidth, 0));
            ImGui::EndDisabled();
            ImGui::SetItemTooltip("Só para controle. Escolha um controle em Dispositivo.");
        } else {
            if (highlighted) {
                ImGui::PushStyleColor(ImGuiCol_Border, ImGui::ColorConvertU32ToFloat4(pressed ? kColPressed : kColAccent));
                ImGui::PushStyleVar(ImGuiStyleVar_FrameBorderSize, 2.0f);
            }
            m_inputCaptureWidget.DrawInputBindButton(bind, SlotFor(bind, device), bindCtx, cellWidth);
            if (ImGui::IsItemHovered()) {
                m_nextHoveredBind = &bind;
            }
            if (highlighted) {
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
        drawList->AddRect(ImVec2(start.x, frameTop), ImVec2(start.x + width, bottom), IM_COL32(255, 255, 255, 45),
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
        cell("Cima", binds.up);
        ImGui::SetCursorPosX(x);
        cell("Esquerda", binds.left);
        ImGui::SameLine(0.0f, gap);
        cell("Direita", binds.right);
        centerIn(x, innerWidth, cellWidth);
        cell("Baixo", binds.down);
    });
    ImGui::Dummy(ImVec2(0, gap * 0.5f));
    box("Analógico", sideWidth, [&] {
        const float x = ImGui::GetCursorPosX();
        centerIn(x, innerWidth, cellWidth);
        cell("Direcional", binds.dpad, true);
    });
    ImGui::EndGroup();
    m_sideHeight = ImGui::GetItemRectSize().y;

    // ---- Center: L and R over the shoulders, the picture, then Start (and Home for player 1) under it --------------
    ImGui::SameLine(0.0f, gap);
    ImGui::BeginGroup();
    {
        const float x = ImGui::GetCursorPosX();
        ImGui::SetCursorPosX(x + centerWidth * 0.08f);
        cell("L", binds.l);
        // SetCursorPosX, not SameLine(offset): inside a group SameLine adds the group's indent a second time
        ImGui::SameLine();
        ImGui::SetCursorPosX(x + centerWidth * 0.92f - cellWidth);
        cell("R", binds.r);
        DrawPicture(binds, portIndex, device, centerWidth);
        centerIn(x, centerWidth, cellWidth);
        cell("Start", binds.start);
        if (home != nullptr) {
            centerIn(x, centerWidth, cellWidth);
            cell("Home", *home, false, &m_homeCaptureTag);
            ImGui::SetItemTooltip("Fecha o jogo e volta para a lista de jogos.");
        }
    }
    ImGui::EndGroup();

    // ---- Right column: face buttons as on the controller, X Y Z over A B C -----------------------------------------
    ImGui::SameLine(0.0f, gap);
    box("Botões", faceSideWidth, [&] {
        cell("X", binds.x);
        ImGui::SameLine(0.0f, gap);
        cell("Y", binds.y);
        ImGui::SameLine(0.0f, gap);
        cell("Z", binds.z);
        cell("A", binds.a);
        ImGui::SameLine(0.0f, gap);
        cell("B", binds.b);
        ImGui::SameLine(0.0f, gap);
        cell("C", binds.c);
    });

    m_unboundActionsWidget.Display();
    m_inputCaptureWidget.DrawCapturePopup();
}

void ControlPadConfigView::DrawPicture(Settings::Input::Port::ControlPad::Binds &binds, uint32 portIndex, int device,
                                       float width) {
    auto *graphics = m_context.serviceLocator.Get<services::GraphicsService>();
    if (m_picture.failed || graphics == nullptr) {
        ImGui::BeginGroup();
        ImGui::Dummy(ImVec2(width, ImGui::GetFontSize() * 2.0f));
        ImGui::TextDisabled("(imagem do controle indisponível)");
        ImGui::EndGroup();
        return;
    }

    // L/R sit above the picture and Start (and Home) under it, so keep it a bit shorter than the side columns
    float drawWidth = width;
    const float aspect = m_picture.size.y / m_picture.size.x;
    const float maxHeight = m_sideHeight * 0.8f;
    if (maxHeight > 0.0f && drawWidth * aspect > maxHeight) {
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
    for (const Hotspot &spot : kHotspots) {
        input::InputBind &bind = binds.*spot.bind;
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
                current = "não definido";
            }
            ImGui::SetTooltip("%s: %s\nClique para mapear, botão direito para apagar", spot.name, current.c_str());
            if (ImGui::IsMouseClicked(ImGuiMouseButton_Left)) {
                m_inputCaptureWidget.BeginCapture(bind, slot, &m_context.controlPadInputs[portIndex]);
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
}

} // namespace app::ui
