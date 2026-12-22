#include "control_pad_config_view.hpp"

#include <app/events/gui_event_factory.hpp>
#include <app/imgui_data.hpp>
#include <app/services/graphics_service.hpp>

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
    , m_unboundActionsWidget(context) {}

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

void ControlPadConfigView::Display(Settings::Input::Port::ControlPad &controllerSettings, uint32 portIndex) {
    auto &settings = GetSettings();
    auto &binds = controllerSettings.binds;

    if (!m_picture.loaded) {
        LoadPicture();
    }

    // Hover state is collected during the frame and applied on the next one
    m_hoveredBind = m_nextHoveredBind;
    m_nextHoveredBind = nullptr;

    if (ImGui::Button("Restaurar padrão")) {
        m_unboundActionsWidget.Capture(settings.ResetBinds(binds, true));
        MakeDirty();
    }
    ImGui::SameLine();
    if (ImGui::Button("Limpar tudo")) {
        m_unboundActionsWidget.Capture(settings.ResetBinds(binds, false));
        MakeDirty();
    }
    ImGui::SameLine();
    ImGui::AlignTextToFramePadding();
    ImGui::TextDisabled("Clique num botão do controle ou da lista para mapear. Botão direito apaga.");
    m_unboundActionsWidget.Display();
    ImGui::Spacing();

    // Three columns (directions, picture, buttons) when there is room; otherwise the picture on top and the two
    // lists side by side below it
    const float fontSize = ImGui::GetFontSize();
    const float spacing = ImGui::GetStyle().ItemSpacing.x * 2.0f;
    const float availWidth = ImGui::GetContentRegionAvail().x;
    const bool wide = availWidth >= fontSize * 46.0f;
    const float sideWidth = wide ? std::clamp(availWidth * 0.27f, fontSize * 13.0f, fontSize * 20.0f)
                                 : std::floor((availWidth - spacing) * 0.5f);
    const float centerWidth = wide ? std::max(fontSize * 10.0f, availWidth - sideWidth * 2.0f - spacing * 2.0f)
                                   : std::min(availWidth, fontSize * 30.0f);
    const float labelWidth = fontSize * 4.8f;

    auto sectionTitle = [&](const char *text) {
        ImGui::Spacing();
        ImGui::PushStyleColor(ImGuiCol_Text, kColSection);
        ImGui::SeparatorText(text);
        ImGui::PopStyleColor();
    };

    auto leftColumn = [&] {
        ImGui::BeginGroup();
        sectionTitle("Direcional");
        DrawBindRow("Cima", binds.up, portIndex, labelWidth, sideWidth);
        DrawBindRow("Baixo", binds.down, portIndex, labelWidth, sideWidth);
        DrawBindRow("Esquerda", binds.left, portIndex, labelWidth, sideWidth);
        DrawBindRow("Direita", binds.right, portIndex, labelWidth, sideWidth);
        sectionTitle("Analógico como direcional");
        DrawBindRow("Eixo", binds.dpad, portIndex, labelWidth, sideWidth);
        sectionTitle("Ombro esquerdo");
        DrawBindRow("L", binds.l, portIndex, labelWidth, sideWidth);
        ImGui::Dummy(ImVec2(sideWidth, 0));
        ImGui::EndGroup();
    };

    auto rightColumn = [&] {
        ImGui::BeginGroup();
        sectionTitle("Botões");
        DrawBindRow("A", binds.a, portIndex, labelWidth, sideWidth);
        DrawBindRow("B", binds.b, portIndex, labelWidth, sideWidth);
        DrawBindRow("C", binds.c, portIndex, labelWidth, sideWidth);
        DrawBindRow("X", binds.x, portIndex, labelWidth, sideWidth);
        DrawBindRow("Y", binds.y, portIndex, labelWidth, sideWidth);
        DrawBindRow("Z", binds.z, portIndex, labelWidth, sideWidth);
        sectionTitle("Ombro direito e Start");
        DrawBindRow("R", binds.r, portIndex, labelWidth, sideWidth);
        DrawBindRow("Start", binds.start, portIndex, labelWidth, sideWidth);
        ImGui::Dummy(ImVec2(sideWidth, 0));
        ImGui::EndGroup();
    };

    if (wide) {
        leftColumn();
        ImGui::SameLine(0.0f, spacing);
        ImGui::BeginGroup();
        DrawPicture(binds, portIndex, centerWidth, true);
        ImGui::EndGroup();
        ImGui::SameLine(0.0f, spacing);
        rightColumn();
    } else {
        ImGui::SetCursorPosX(ImGui::GetCursorPosX() + std::max(0.0f, (availWidth - centerWidth) * 0.5f));
        ImGui::BeginGroup();
        DrawPicture(binds, portIndex, centerWidth, false);
        ImGui::EndGroup();
        leftColumn();
        ImGui::SameLine(0.0f, spacing);
        rightColumn();
    }

    ImGui::Spacing();
    ImGui::Spacing();
    if (ImGui::CollapsingHeader("Todas as teclas (até 5 por botão)")) {
        DrawFullTable(binds, portIndex);
    }

    m_inputCaptureWidget.DrawCapturePopup();
}

void ControlPadConfigView::DrawBindRow(const char *label, input::InputBind &bind, uint32 portIndex, float labelWidth,
                                       float rowWidth) {
    const bool highlighted = m_hoveredBind == &bind;

    const ImVec2 rowStart = ImGui::GetCursorScreenPos();
    ImGui::AlignTextToFramePadding();
    ImGui::PushStyleColor(ImGuiCol_Text, highlighted ? kColLabelActive : kColLabel);
    ImGui::TextUnformatted(label);
    ImGui::PopStyleColor();

    // Two bind slots side by side; the full table below has all five
    const float spacing = ImGui::GetStyle().ItemSpacing.x;
    const float buttonWidth = std::floor((rowWidth - labelWidth - spacing) * 0.5f - spacing * 0.5f);
    ImGui::SameLine(rowStart.x - ImGui::GetWindowPos().x + ImGui::GetScrollX() + labelWidth);
    if (highlighted) {
        ImGui::PushStyleColor(ImGuiCol_Border, ImGui::ColorConvertU32ToFloat4(kColAccent));
        ImGui::PushStyleVar(ImGuiStyleVar_FrameBorderSize, 1.5f);
    }
    m_inputCaptureWidget.DrawInputBindButton(bind, 0, &m_context.controlPadInputs[portIndex], buttonWidth);
    bool hovered = ImGui::IsItemHovered();
    ImGui::SameLine();
    m_inputCaptureWidget.DrawInputBindButton(bind, 1, &m_context.controlPadInputs[portIndex], buttonWidth);
    hovered |= ImGui::IsItemHovered();
    if (highlighted) {
        ImGui::PopStyleVar();
        ImGui::PopStyleColor();
    }

    if (hovered) {
        m_nextHoveredBind = &bind;
    }
}

void ControlPadConfigView::DrawPicture(Settings::Input::Port::ControlPad::Binds &binds, uint32 portIndex, float width,
                                       bool alignWithColumns) {
    auto *graphics = m_context.serviceLocator.Get<services::GraphicsService>();
    if (m_picture.failed || graphics == nullptr) {
        ImGui::Dummy(ImVec2(width, ImGui::GetFontSize() * 2.0f));
        ImGui::TextDisabled("(imagem do controle indisponível)");
        return;
    }

    const float aspect = m_picture.size.y / m_picture.size.x;
    const float height = std::floor(width * aspect);

    // Center the picture vertically against the side columns
    if (alignWithColumns) {
        ImGui::Dummy(ImVec2(width, ImGui::GetFontSize() * 2.5f));
    }
    const ImVec2 pos = ImGui::GetCursorScreenPos();
    ImGui::InvisibleButton("##pad_picture", ImVec2(width, height));
    const bool pictureHovered = ImGui::IsItemHovered();

    ImDrawList *drawList = ImGui::GetWindowDrawList();
    drawList->AddImage(graphics->GetImGuiTextureID(m_picture.texture), pos, ImVec2(pos.x + width, pos.y + height));

    const ImVec2 mouse = ImGui::GetMousePos();
    for (const Hotspot &spot : kHotspots) {
        input::InputBind &bind = binds.*spot.bind;
        const ImVec2 center(pos.x + spot.x * width, pos.y + spot.y * height);
        const float radius = spot.radius * width;

        const float dx = mouse.x - center.x;
        const float dy = mouse.y - center.y;
        const bool spotHovered = pictureHovered && dx * dx + dy * dy <= radius * radius;

        if (spotHovered) {
            m_nextHoveredBind = &bind;
            ImGui::SetTooltip("%s: %s\nClique para mapear, botão direito para apagar", spot.name,
                              input::ToHumanString(bind.elements[0]).c_str());
            if (ImGui::IsMouseClicked(ImGuiMouseButton_Left)) {
                m_inputCaptureWidget.BeginCapture(bind, 0, &m_context.controlPadInputs[portIndex]);
            } else if (ImGui::IsMouseClicked(ImGuiMouseButton_Right)) {
                m_context.inputContext.CancelCapture();
                bind.elements[0] = {};
                m_context.EnqueueEvent(events::gui::RebindInputs());
                MakeDirty();
            }
        }

        if (m_hoveredBind == &bind || spotHovered) {
            drawList->AddCircleFilled(center, radius, kColAccentFill);
            drawList->AddCircle(center, radius, kColAccent, 0, std::max(2.0f, width * 0.004f));
        } else if (pictureHovered) {
            // While the mouse is over the picture, show faintly which buttons can be clicked
            drawList->AddCircle(center, radius, kColHint, 0, 1.0f);
        }
    }
}

void ControlPadConfigView::DrawFullTable(Settings::Input::Port::ControlPad::Binds &binds, uint32 portIndex) {
    const YmirImGuiData *imguiData = GetYmirImGuiData();
    if (ImGui::BeginTable("hotkeys", 1 + input::kNumBindsPerInput, ImGuiTableFlags_SizingStretchProp)) {
        ImGui::TableSetupColumn("Botão", ImGuiTableColumnFlags_WidthFixed, 70.0f * imguiData->displayScale);
        for (size_t i = 0; i < input::kNumBindsPerInput; i++) {
            ImGui::TableSetupColumn(fmt::format("Tecla {}", i + 1).c_str(), ImGuiTableColumnFlags_WidthStretch, 1.0f);
        }
        ImGui::TableHeadersRow();

        auto drawRow = [&](input::InputBind &bind) {
            ImGui::TableNextRow();
            if (ImGui::TableNextColumn()) {
                ImGui::AlignTextToFramePadding();
                ImGui::TextUnformatted(bind.action.name);
            }
            for (uint32 i = 0; i < input::kNumBindsPerInput; i++) {
                if (ImGui::TableNextColumn()) {
                    m_inputCaptureWidget.DrawInputBindButton(bind, i, &m_context.controlPadInputs[portIndex]);
                }
            }
        };

        drawRow(binds.a);
        drawRow(binds.b);
        drawRow(binds.c);
        drawRow(binds.x);
        drawRow(binds.y);
        drawRow(binds.z);
        drawRow(binds.l);
        drawRow(binds.r);
        drawRow(binds.start);
        drawRow(binds.up);
        drawRow(binds.down);
        drawRow(binds.left);
        drawRow(binds.right);
        drawRow(binds.dpad);

        ImGui::EndTable();
    }
}

} // namespace app::ui
