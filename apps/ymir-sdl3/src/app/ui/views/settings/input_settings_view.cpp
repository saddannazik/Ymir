#include "input_settings_view.hpp"

#include <app/events/gui_event_factory.hpp>

#include <app/ui/widgets/common_widgets.hpp>
#include <app/ui/widgets/peripheral_widgets.hpp>

#include <app/input/input_utils.hpp>

#include <ymir/hw/smpc/smpc.hpp>

#include <app/imgui_data.hpp>

#include <SDL3/SDL_misc.h>

using namespace ymir;

namespace app::ui {

InputSettingsView::InputSettingsView(SharedContext &context)
    : SettingsViewBase(context)
    , m_controlPadView(context)
    , m_analogPadView(context)
    , m_arcadeRacerView(context)
    , m_missionStickView(context)
    , m_virtuaGunView(context)
    , m_shuttleMouseView(context) {}

void InputSettingsView::Display() {
    // Visionmir: one tab per player plus a tab with the general options
    if (!ImGui::BeginTabBar("##input_tabs")) {
        return;
    }
    if (ImGui::BeginTabItem("Jogador 1")) {
        DisplayPlayer(0);
        ImGui::EndTabItem();
    }
    if (ImGui::BeginTabItem("Jogador 2")) {
        DisplayPlayer(1);
        ImGui::EndTabItem();
    }

    // Players 3 and 4 need a multitap, which Ymir doesn't emulate yet
    ImGui::BeginDisabled();
    if (ImGui::BeginTabItem("Jogador 3")) {
        ImGui::EndTabItem();
    }
    ImGui::SetItemTooltip("Precisa de um multitap, que o Ymir ainda não emula.");
    if (ImGui::BeginTabItem("Jogador 4")) {
        ImGui::EndTabItem();
    }
    ImGui::SetItemTooltip("Precisa de um multitap, que o Ymir ainda não emula.");
    ImGui::EndDisabled();

    if (ImGui::BeginTabItem("Opções")) {
        DisplayOptions();
        ImGui::EndTabItem();
    }
    ImGui::EndTabBar();
}

void InputSettingsView::DisplayPlayer(uint32 portIndex) {
    ImGui::Spacing();

    // Controller type for this player
    if (MakeDirty(widgets::PeripheralSelector(m_context, portIndex + 1, false))) {
        m_context.EnqueueEvent(events::gui::RebindInputs());
    }
    ImGui::Spacing();

    peripheral::PeripheralType type;
    {
        std::unique_lock lock{m_context.locks.peripherals};
        auto &smpc = m_context.saturn.GetSMPC();
        auto &port = portIndex == 0 ? smpc.GetPeripheralPort1() : smpc.GetPeripheralPort2();
        type = port.GetPeripheral().GetType();
    }

    auto &settings = GetSettings().input.ports[portIndex];
    ImGui::PushID((int)portIndex);
    switch (type) {
        using enum peripheral::PeripheralType;
    case None: ImGui::TextDisabled("Nenhum controle conectado nesta porta."); break;
    case ControlPad: m_controlPadView.Display(settings.controlPad, portIndex); break;
    case AnalogPad: m_analogPadView.Display(settings.analogPad, portIndex); break;
    case ArcadeRacer: m_arcadeRacerView.Display(settings.arcadeRacer, portIndex); break;
    case MissionStick: m_missionStickView.Display(settings.missionStick, portIndex); break;
    case VirtuaGun: m_virtuaGunView.Display(settings.virtuaGun, portIndex); break;
    case ShuttleMouse: m_shuttleMouseView.Display(settings.shuttleMouse, portIndex); break;
    }
    ImGui::PopID();
}

void InputSettingsView::DisplayOptions() {
    const YmirImGuiData *imguiData = GetYmirImGuiData();
    auto &settings = GetSettings().input;

    ImGui::PushTextWrapPos(ImGui::GetCursorPosX() + ImGui::GetContentRegionAvail().x);

    // -------------------------------------------------------------------------

    ImGui::PushFont(imguiData->fonts.sansSerif.bold, imguiData->fontSizes.large);
    ImGui::SeparatorText("Mouse");
    ImGui::PopFont();

    auto mouseCaptureModeRadio = [&](const char *name, Settings::Input::Mouse::CaptureMode value,
                                     const char *explanation) {
        if (MakeDirty(ImGui::RadioButton(name, settings.mouse.captureMode == value))) {
            settings.mouse.captureMode = value;
        }
        widgets::ExplanationTooltip(explanation, imguiData->displayScale);
    };

    ImGui::AlignTextToFramePadding();
    ImGui::TextUnformatted("Modo de captura:");
    ImGui::SameLine();
    mouseCaptureModeRadio("Cursor do sistema", Settings::Input::Mouse::CaptureMode::SystemCursor,
                          "Liga o cursor do mouse a uma única Virtua Gun.\n"
                          "\n"
                          "É o modo mais confortável: basta apontar o cursor para a tela e clicar para atirar. "
                          "O cursor continua funcionando nos menus.\n"
                          "\n"
                          "Para ligar uma pistola ao mouse, clique na tela; a primeira disponível é usada. "
                          "Neste modo o mouse só controla uma pistola.\n"
                          "\n"
                          "Funciona só com a Virtua Gun. Se houver um Shuttle Mouse conectado, "
                          "esta escolha é ignorada e vale o modo Mouse físico.");
    ImGui::SameLine();
    mouseCaptureModeRadio(
        "Mouse físico", Settings::Input::Mouse::CaptureMode::PhysicalMouse,
        "Liga um mouse físico a uma Virtua Gun.\n"
        "\n"
        "Permite usar vários mouses ao mesmo tempo, um por controle.\n"
        "\n"
        "Para ligar, primeiro capture o cursor clicando na tela com qualquer mouse. "
        "Depois clique com cada mouse que quiser usar; cada um fica com o primeiro controle disponível.\n"
        ""
        "\n"
        "Enquanto algum mouse estiver capturado, o cursor do sistema fica desativado. Aperte ESC para soltar todos "
        "e recuperar o cursor.\n"
        "O cursor também volta se o Visionmir perder o foco ou se alguma janela abrir, como as configurações pelo "
        "atalho "
        "ou uma parada do depurador.");

    MakeDirty(ImGui::Checkbox("Prender o cursor dentro da janela", &settings.mouse.lockToDisplay));
    widgets::ExplanationTooltip("Ligado, no modo Cursor do sistema, o cursor não sai da área da janela."
                                "",
                                imguiData->displayScale);

    // TODO: preferred device capture order

    // -------------------------------------------------------------------------

    ImGui::PushFont(imguiData->fonts.sansSerif.bold, imguiData->fontSizes.large);
    ImGui::SeparatorText("Controles (gamepads)");
    ImGui::PopFont();

    if (m_context.gameControllerDBCount == 0) {
        ImGui::TextUnformatted("Base de dados de controles não encontrada ou vazia");
    } else {
        ImGui::Text("Base de dados de controles: %d controles", m_context.gameControllerDBCount);
    }
    ImGui::TextUnformatted("Arquivos da base:");
    ImGui::Indent();
    ImGui::Text("Incluída no emulador: %s",
                fmt::format("{}", Profile::GetPortableProfilePath() / kGameControllerDBFile).c_str());
    ImGui::Text("No seu perfil: %s",
                fmt::format("{}", m_context.profile.GetPath(ProfilePath::Root) / kGameControllerDBFile).c_str());
    ImGui::Unindent();
    if (ImGui::Button("Abrir pasta do emulador##gamecontrollerdb")) {
        SDL_OpenURL(fmt::format("file:///{}", Profile::GetPortableProfilePath()).c_str());
    }
    ImGui::SameLine();
    if (ImGui::Button("Abrir pasta do perfil##gamecontrollerdb")) {
        SDL_OpenURL(fmt::format("file:///{}", m_context.profile.GetPath(ProfilePath::Root)).c_str());
    }
    ImGui::SameLine();
    if (ImGui::Button("Recarregar a base")) {
        m_context.EnqueueEvent(events::gui::ReloadGameControllerDatabase());
    }

    if (ImGui::BeginTable("input_settings", 2, ImGuiTableFlags_SizingStretchProp)) {
        ImGui::TableSetupColumn("left", ImGuiTableColumnFlags_WidthFixed);
        ImGui::TableSetupColumn("right", ImGuiTableColumnFlags_WidthStretch);

        ImGui::TableNextRow();
        if (ImGui::TableNextColumn()) {
            ImGui::TextUnformatted("Zona morta do analógico esquerdo");
            widgets::ExplanationTooltip("Ajusta a zona morta do analógico esquerdo.\n"
                                        "Fora dela, o movimento vai de 0 a 1 de forma linear.",
                                        imguiData->displayScale);
        }
        if (ImGui::TableNextColumn()) {
            float dz = settings.gamepad.lsDeadzone * 100.0f;
            ImGui::SetNextItemWidth(-1.0f);
            if (MakeDirty(
                    ImGui::SliderFloat("##ls_deadzones", &dz, 5.f, 90.f, "%.2f%%", ImGuiSliderFlags_AlwaysClamp))) {
                settings.gamepad.lsDeadzone = dz / 100.0f;
            }
        }

        ImGui::TableNextRow();
        if (ImGui::TableNextColumn()) {
            ImGui::TextUnformatted("Zona morta do analógico direito");
            widgets::ExplanationTooltip("Ajusta a zona morta do analógico direito.\n"
                                        "Fora dela, o movimento vai de 0 a 1 de forma linear.",
                                        imguiData->displayScale);
        }
        if (ImGui::TableNextColumn()) {
            float dz = settings.gamepad.rsDeadzone * 100.0f;
            ImGui::SetNextItemWidth(-1.0f);
            if (MakeDirty(
                    ImGui::SliderFloat("##rs_deadzones", &dz, 5.f, 90.f, "%.2f%%", ImGuiSliderFlags_AlwaysClamp))) {
                settings.gamepad.rsDeadzone = dz / 100.0f;
            }
        }

        ImGui::TableNextRow();
        if (ImGui::TableNextColumn()) {
            ImGui::TextUnformatted("Sensibilidade do analógico como botão");
            widgets::ExplanationTooltip("Define o quanto é preciso empurrar o analógico para valer como um botão.",
                                        imguiData->displayScale);
        }
        if (ImGui::TableNextColumn()) {
            float sens = settings.gamepad.analogToDigitalSensitivity * 100.0f;
            ImGui::SetNextItemWidth(-1.0f);
            if (MakeDirty(ImGui::SliderFloat("##analog_to_digital_sens", &sens, 5.f, 90.f, "%.2f%%",
                                             ImGuiSliderFlags_AlwaysClamp))) {
                settings.gamepad.analogToDigitalSensitivity = sens / 100.0f;
            }
        }

        ImGui::EndTable();
    }

    auto *drawList = ImGui::GetWindowDrawList();

    auto &inputContext = m_context.inputContext;

    for (uint32 id : inputContext.GetConnectedGamepads()) {
        auto [lsx, lsy] = inputContext.GetAxis2D(id, input::GamepadAxis2D::LeftStick);
        auto [rsx, rsy] = inputContext.GetAxis2D(id, input::GamepadAxis2D::RightStick);
        auto lt = inputContext.GetAxis1D(id, input::GamepadAxis1D::LeftTrigger);
        auto rt = inputContext.GetAxis1D(id, input::GamepadAxis1D::RightTrigger);

        static constexpr float kWidgetSize = 100.0f;
        static constexpr ImU32 kBorderColor = 0xE0F5D4C6;
        static constexpr ImU32 kBackgroundColor = 0xAA401A0A;
        static constexpr ImU32 kDeadzoneBackgroundColor = 0xC02F2A69;
        static constexpr ImU32 kSensBackgroundColor = 0xC02A5669;
        static constexpr ImU32 kAxisActiveColor = 0xF05FF58F;
        static constexpr ImU32 kAxisAtRestColor = 0xF08F5FF5;

        const ImU32 textColor = ImGui::ColorConvertFloat4ToU32(ImGui::GetStyle().Colors[ImGuiCol_Text]);

        const float widgetSize = kWidgetSize * imguiData->displayScale;

        auto drawStick = [&](const char *name, float x, float y, float dz, float sens) {
            static constexpr float kArrowSize = 8.0f;
            static constexpr float kPadding = 4.0f;
            static constexpr float kCircleRadius = (kWidgetSize - kArrowSize - kPadding) * 0.5f;
            static constexpr ImU32 kOctantLineColor = 0x9AA89992;
            static constexpr ImU32 kOrthoLineColor = 0x755C504A;
            static constexpr ImU32 kStickLineColor = 0xE0BAD1DB;
            static constexpr ImU32 kAdjustedStickPointColor = 0xF0F58F5F;
            static constexpr ImU32 kArrowColor = kAxisActiveColor;

            const float arrowSize = kArrowSize * imguiData->displayScale;
            const float circleRadius = kCircleRadius * imguiData->displayScale;

            const float lineSpacing = ImGui::GetStyle().ItemSpacing.y;
            const float lineHeight = ImGui::GetTextLineHeightWithSpacing();

            const float circleBorderThickness = 1.5f * imguiData->displayScale;
            const float octantLineThickness = 1.0f * imguiData->displayScale;
            const float orthoLineThickness = 0.7f * imguiData->displayScale;
            const float stickLineThickness = 1.2f * imguiData->displayScale;
            const float stickPointRadius = 2.0f * imguiData->displayScale;

            const auto pos = ImGui::GetCursorScreenPos();
            const float left = pos.x;
            const float top = pos.y;
            const float right = pos.x + widgetSize;
            const float bottom = pos.y + widgetSize;
            const ImVec2 center{pos.x + widgetSize * 0.5f, pos.y + widgetSize * 0.5f};

            const auto [xAdj, yAdj] = input::ApplyDeadzone(x, y, dz);
            const bool zero = xAdj == 0.0f && yAdj == 0.0f;

            ImGui::Dummy(ImVec2(widgetSize, widgetSize + lineSpacing + lineHeight * 3));

            static constexpr ImVec2 kOctantDir{0.38268343f, 0.9238795f};
            static constexpr ImVec2 kDiagonalDir{0.70710678f, 0.70710678f};

            // Circle background, sensitivity zone, deadzone
            drawList->AddCircleFilled(center, circleRadius, kBackgroundColor);
            drawList->AddCircleFilled(center, (dz + (1.0f - dz) * sens) * circleRadius, kSensBackgroundColor);
            drawList->AddCircleFilled(center, dz * circleRadius, kDeadzoneBackgroundColor);

            // Octant dividers
            drawList->AddLine(ImVec2(center.x + kOctantDir.x * circleRadius, center.y + kOctantDir.y * circleRadius),
                              ImVec2(center.x - kOctantDir.x * circleRadius, center.y - kOctantDir.y * circleRadius),
                              kOctantLineColor, octantLineThickness);
            drawList->AddLine(ImVec2(center.x - kOctantDir.x * circleRadius, center.y + kOctantDir.y * circleRadius),
                              ImVec2(center.x + kOctantDir.x * circleRadius, center.y - kOctantDir.y * circleRadius),
                              kOctantLineColor, octantLineThickness);
            drawList->AddLine(ImVec2(center.x + kOctantDir.y * circleRadius, center.y + kOctantDir.x * circleRadius),
                              ImVec2(center.x - kOctantDir.y * circleRadius, center.y - kOctantDir.x * circleRadius),
                              kOctantLineColor, octantLineThickness);
            drawList->AddLine(ImVec2(center.x - kOctantDir.y * circleRadius, center.y + kOctantDir.x * circleRadius),
                              ImVec2(center.x + kOctantDir.y * circleRadius, center.y - kOctantDir.x * circleRadius),
                              kOctantLineColor, octantLineThickness);

            // Orthogonals and diagonals
            drawList->AddLine(ImVec2(center.x, top + arrowSize), ImVec2(center.x, bottom - arrowSize), kOrthoLineColor,
                              orthoLineThickness);
            drawList->AddLine(ImVec2(left + arrowSize, center.y), ImVec2(right - arrowSize, center.y), kOrthoLineColor,
                              orthoLineThickness);
            drawList->AddLine(
                ImVec2(center.x + kDiagonalDir.x * circleRadius, center.y + kDiagonalDir.y * circleRadius),
                ImVec2(center.x - kDiagonalDir.x * circleRadius, center.y - kDiagonalDir.y * circleRadius),
                kOrthoLineColor, orthoLineThickness);
            drawList->AddLine(
                ImVec2(center.x - kDiagonalDir.x * circleRadius, center.y + kDiagonalDir.y * circleRadius),
                ImVec2(center.x + kDiagonalDir.x * circleRadius, center.y - kDiagonalDir.y * circleRadius),
                kOrthoLineColor, orthoLineThickness);

            // Border
            drawList->AddCircle(center, circleRadius, kBorderColor, 0, circleBorderThickness);

            // Stick line
            const ImVec2 stickPos{center.x + x * circleRadius, center.y + y * circleRadius};
            drawList->AddLine(center, stickPos, kStickLineColor, stickLineThickness);
            drawList->AddCircleFilled(stickPos, stickPointRadius, zero ? kAxisAtRestColor : kAxisActiveColor);

            if (!zero) {
                const ImVec2 adjustedStickPos{center.x + xAdj * circleRadius, center.y + yAdj * circleRadius};
                drawList->AddCircle(adjustedStickPos, stickPointRadius, kAdjustedStickPointColor);
            }

            auto drawText = [&](const char *text, float lineNum, ImU32 color) {
                const float textWidth = ImGui::CalcTextSize(text).x;
                drawList->AddText(ImVec2(center.x - textWidth * 0.5f, bottom + lineSpacing + lineHeight * lineNum),
                                  color, text);
            };

            // Label and values
            drawText(name, 0, textColor);
            drawText(fmt::format("{:.2f}x{:.2f} ({:.2f})", x, y, sqrt(x * x + y * y)).c_str(), 1,
                     zero ? kAxisAtRestColor : kAxisActiveColor);
            drawText(fmt::format("{:.2f}x{:.2f} ({:.2f})", xAdj, yAdj, sqrt(xAdj * xAdj + yAdj * yAdj)).c_str(), 2,
                     kAdjustedStickPointColor);

            // D-Pad arrows
            const float distSq = xAdj * xAdj + yAdj * yAdj;
            if (distSq > 0.0f && distSq >= sens * sens) {
                static constexpr uint32 kPosX = 1u << 0u;
                static constexpr uint32 kNegX = 1u << 1u;
                static constexpr uint32 kPosY = 1u << 2u;
                static constexpr uint32 kNegY = 1u << 3u;
                const uint32 out = input::AnalogToDigital2DAxis(x, y, sens, kPosX, kNegX, kPosY, kNegY);

                float digX = (out & kPosX) ? +1.0f : (out & kNegX) ? -1.0f : 0.0f;
                float digY = (out & kPosY) ? +1.0f : (out & kNegY) ? -1.0f : 0.0f;
                const float dist = sqrt(digX * digX + digY * digY);
                digX /= dist;
                digY /= dist;

                const ImVec2 arrowBase{center.x + digX * circleRadius, center.y + digY * circleRadius};
                const ImVec2 arrowHead{center.x + digX * (circleRadius + arrowSize),
                                       center.y + digY * (circleRadius + arrowSize)};

                const ImVec2 triangle[3] = {
                    arrowHead,
                    {arrowBase.x - digY * arrowSize, arrowBase.y + digX * arrowSize},
                    {arrowBase.x + digY * arrowSize, arrowBase.y - digX * arrowSize},
                };

                drawList->AddConvexPolyFilled(triangle, std::size(triangle), kArrowColor);
            }
        };

        auto drawTrigger = [&](const char *name, float value, float sens) {
            // TODO: draw vertical bar
            static constexpr float kWidth = 50.0f;

            const float width = kWidth * imguiData->displayScale;
            const float height = widgetSize;

            const float lineSpacing = ImGui::GetStyle().ItemSpacing.y;
            const float lineHeight = ImGui::GetTextLineHeightWithSpacing();

            const auto pos = ImGui::GetCursorScreenPos();
            const float left = pos.x;
            const float top = pos.y;
            const float right = pos.x + width;
            const float bottom = pos.y + height;
            const ImVec2 center{pos.x + width * 0.5f, pos.y + height * 0.5f};

            const float borderThickness = 1.5f * imguiData->displayScale;

            const bool active = value >= sens;

            auto drawText = [&](const char *text, float lineNum, ImU32 color) {
                const float textWidth = ImGui::CalcTextSize(text).x;
                drawList->AddText(ImVec2(center.x - textWidth * 0.5f, bottom + lineSpacing + lineHeight * lineNum),
                                  color, text);
            };

            ImGui::Dummy(ImVec2(width, height + lineSpacing + lineHeight * 2));

            // Background, sensitivity area, current value, border
            drawList->AddRectFilled(ImVec2(left, top), ImVec2(right, bottom), kBackgroundColor);
            drawList->AddRectFilled(ImVec2(left, bottom - height * sens), ImVec2(right, bottom),
                                    kDeadzoneBackgroundColor);
            drawList->AddRectFilled(ImVec2(left, bottom - height * value), ImVec2(right, bottom),
                                    active ? kAxisActiveColor : kAxisAtRestColor);
            drawList->AddRect(ImVec2(left, top), ImVec2(right, bottom), kBorderColor, 0.0f, borderThickness);

            // Label and values
            drawText(name, 0, textColor);
            drawText(fmt::format("{:.2f}%", value * 100.0f).c_str(), 1, active ? kAxisActiveColor : kAxisAtRestColor);
        };

        ImGui::PushFont(imguiData->fonts.sansSerif.bold, imguiData->fontSizes.medium);
        ImGui::Text("Controle %u", id + 1);
        ImGui::PopFont();
        ImGui::PushID(id);
        drawStick("Analógico esquerdo", lsx, lsy, settings.gamepad.lsDeadzone,
                  settings.gamepad.analogToDigitalSensitivity);
        ImGui::SameLine();
        drawStick("Analógico direito", rsx, rsy, settings.gamepad.rsDeadzone,
                  settings.gamepad.analogToDigitalSensitivity);
        ImGui::SameLine();
        drawTrigger("LT", lt, settings.gamepad.analogToDigitalSensitivity);
        ImGui::SameLine();
        drawTrigger("RT", rt, settings.gamepad.analogToDigitalSensitivity);
        ImGui::PopID();
    }

    ImGui::PopTextWrapPos();
}

} // namespace app::ui
