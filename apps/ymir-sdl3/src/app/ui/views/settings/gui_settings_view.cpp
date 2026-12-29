#include "gui_settings_view.hpp"

#include <app/i18n.hpp>
#include <app/ui/widgets/common_widgets.hpp>

#include <app/imgui_data.hpp>

#include <ymir/sys/clocks.hpp>

namespace app::ui {

GUISettingsView::GUISettingsView(SharedContext &context)
    : SettingsViewBase(context) {}

void GUISettingsView::Display() {
    const YmirImGuiData *imguiData = GetYmirImGuiData();
    auto &settings = GetSettings();
    auto &guiSettings = settings.gui;

    // -----------------------------------------------------------------------------------------------------------------

    ImGui::PushFont(imguiData->fonts.sansSerif.bold, imguiData->fontSizes.large);
    ImGui::SeparatorText(TR("Geral"));
    ImGui::PopFont();

    MakeDirty(ImGui::Checkbox(TR("Mostrar o nome do jogo na barra de título"), &guiSettings.showGameNameOnTitleBar));
    MakeDirty(
        ImGui::Checkbox(TR("Mostrar desempenho na barra de título"), &guiSettings.showPerformanceOnTitleBar));
    widgets::ExplanationTooltip("Mostra a velocidade da emulação e as taxas de quadros do VDP2, VDP1 e da interface na barra de título");


    // -----------------------------------------------------------------------------------------------------------------

    ImGui::PushFont(imguiData->fonts.sansSerif.bold, imguiData->fontSizes.large);
    ImGui::SeparatorText(TR("Tamanho da interface"));
    ImGui::PopFont();

    // Round scale to steps of 25% and clamp to 100%-200% range
    bool overrideUIScale = guiSettings.overrideUIScale;
    double uiScale = overrideUIScale ? guiSettings.uiScale.Get() : imguiData->displayScale;
    uiScale = std::round(uiScale / 0.25) * 0.25;
    uiScale = std::clamp(uiScale, 1.00, 2.00);

    if (MakeDirty(ImGui::Checkbox(fmt::format("Definir o tamanho da interface (atual: {:.0f}%)", uiScale * 100.0).c_str(),
                                  &overrideUIScale))) {
        guiSettings.overrideUIScale = overrideUIScale;
        // Use current DPI setting when enabling the override
        if (overrideUIScale) {
            guiSettings.uiScale = uiScale;
        }
    }

    ImGui::Indent();
    if (!overrideUIScale) {
        ImGui::BeginDisabled();
    }
    if (MakeDirty(ImGui::RadioButton("100%##ui_scale", uiScale == 1.0))) {
        guiSettings.uiScale = 1.00;
    }
    ImGui::SameLine();
    if (MakeDirty(ImGui::RadioButton("125%##ui_scale", uiScale == 1.25))) {
        guiSettings.uiScale = 1.25;
    }
    ImGui::SameLine();
    if (MakeDirty(ImGui::RadioButton("150%##ui_scale", uiScale == 1.50))) {
        guiSettings.uiScale = 1.50;
    }
    ImGui::SameLine();
    if (MakeDirty(ImGui::RadioButton("175%##ui_scale", uiScale == 1.75))) {
        guiSettings.uiScale = 1.75;
    }
    ImGui::SameLine();
    if (MakeDirty(ImGui::RadioButton("200%##ui_scale", uiScale == 2.00))) {
        guiSettings.uiScale = 2.00;
    }
    if (!overrideUIScale) {
        ImGui::EndDisabled();
    }
    ImGui::Unindent();

    // -----------------------------------------------------------------------------------------------------------------

    ImGui::PushFont(imguiData->fonts.sansSerif.bold, imguiData->fontSizes.large);
    ImGui::SeparatorText(TR("Comportamento"));
    ImGui::PopFont();

    MakeDirty(ImGui::Checkbox(TR("Lembrar posição e tamanho da janela"), &guiSettings.rememberWindowGeometry));
    widgets::ExplanationTooltip("Ligado, a posição e o tamanho da janela são restaurados na próxima vez que o programa abrir."
                                "");

    // -----------------------------------------------------------------------------------------------------------------

    ImGui::PushFont(imguiData->fonts.sansSerif.bold, imguiData->fontSizes.large);
    ImGui::SeparatorText(TR("Informações na tela"));
    ImGui::PopFont();

    MakeDirty(ImGui::Checkbox(TR("Mostrar mensagens"), &guiSettings.showMessages));
    widgets::ExplanationTooltip(
        "Ligado, as mensagens de aviso aparecem no canto superior esquerdo da janela.");

    const bool isPAL = settings.system.videoStandard.Get() == ymir::core::config::sys::VideoStandard::PAL;

    MakeDirty(ImGui::Checkbox(TR("Mostrar taxa de quadros"), &guiSettings.showFrameRateOSD));
    widgets::ExplanationTooltip(
        fmt::format(
            "Mostra um pequeno quadro com as taxas de quadros do VDP2, VDP1 e da interface, e a velocidade da emulação.\n"
            "\n"
            "- A taxa do VDP2 indica a velocidade geral do emulador. Se ficar abaixo de 60 ou 50 fps (NTSC ou PAL) "
            "com a velocidade em 100%, o PC não está dando conta. (O padrão de vídeo atual "
            "é {0}, então a taxa esperada é {1:.0f}.)\n"
            "- A taxa do VDP1 varia conforme o jogo; metade ou um terço da taxa do VDP2 é comum. "
            "Pode ser zero ou até passar de {1:.0f} fps.\n"
            "- A taxa da interface indica a rapidez com que a tela é atualizada. Deve ser igual à do monitor "
            "ou à taxa esperada do VDP2. Com a sincronização de vídeo ligada, a interface acompanha o emulador para "
            "deixar a imagem fluida em PCs capazes com monitores de taxa variável.\n"
            "- A velocidade indica a velocidade desejada da emulação (ajustável). 100% é a velocidade real.",
            (isPAL ? "PAL" : "NTSC"), (isPAL ? ymir::sys::kPALFrameRate : ymir::sys::kNTSCFrameRate))
            .c_str());
    ImGui::Indent();
    auto frameRateOSDOption = [&](const char *name, Settings::GUI::FrameRateOSDPosition value) {
        if (MakeDirty(ImGui::RadioButton(name, guiSettings.frameRateOSDPosition == value))) {
            guiSettings.frameRateOSDPosition = value;
        }
    };
    frameRateOSDOption("Superior esquerdo##fps_osd", Settings::GUI::FrameRateOSDPosition::TopLeft);
    ImGui::SameLine();
    frameRateOSDOption("Superior direito##fps_osd", Settings::GUI::FrameRateOSDPosition::TopRight);
    ImGui::SameLine();
    frameRateOSDOption("Inferior esquerdo##fps_osd", Settings::GUI::FrameRateOSDPosition::BottomLeft);
    ImGui::SameLine();
    frameRateOSDOption("Inferior direito##fps_osd", Settings::GUI::FrameRateOSDPosition::BottomRight);
    ImGui::Unindent();

    MakeDirty(
        ImGui::Checkbox(TR("Mostrar indicador de velocidade alterada"), &guiSettings.showSpeedIndicatorForAllSpeeds));
    widgets::ExplanationTooltip(
        "Ligado, o indicador aparece sempre que a velocidade for diferente de 100%.\n"
        "Desligado, só aparece no modo turbo.\n"
        "O indicador sempre aparece com o jogo pausado ou voltando no tempo.");

    // -----------------------------------------------------------------------------------------------------------------
    // Visionmir: box with the cover and the name of the game when it's opened

    ImGui::PushFont(imguiData->fonts.sansSerif.bold, imguiData->fontSizes.large);
    ImGui::SeparatorText(TR("Ao abrir um jogo"));
    ImGui::PopFont();

    // Options of one box (game or profile). The other box's place can't be chosen: it's dimmed, with a message.
    struct BoxOptions {
        bool *show;
        int *mode;
        int *position;
        int *seconds;
    };
    BoxOptions gameBox{&guiSettings.launchBox, &guiSettings.launchBoxMode, &guiSettings.launchBoxPosition,
                       &guiSettings.launchBoxSeconds};
    BoxOptions profileBox{&guiSettings.profileBox, &guiSettings.profileBoxMode, &guiSettings.profileBoxPosition,
                          &guiSettings.profileBoxSeconds};
    auto drawBox = [&](const char *id, BoxOptions box, const BoxOptions &other, const char *showLabel,
                       const char *showHelp, const char *secondsLabel, const char *busyText) {
        MakeDirty(ImGui::Checkbox(TR(showLabel), box.show));
        widgets::ExplanationTooltip(TR(showHelp));

        ImGui::Indent();
        ImGui::BeginDisabled(!*box.show);

        auto busyTooltip = [&] {
            if (ImGui::IsItemHovered(ImGuiHoveredFlags_AllowWhenDisabled)) {
                ImGui::SetTooltip("%s", TR(busyText));
            }
        };

        ImGui::PushID(id);
        ImGui::TextUnformatted(TR("Modo da caixa"));
        if (MakeDirty(ImGui::RadioButton(TR("Pequena##box_mode"), *box.mode == 0))) {
            *box.mode = 0;
        }
        ImGui::SameLine();
        {
            const bool busy = *other.show && *other.mode == 1;
            ImGui::BeginDisabled(busy);
            if (MakeDirty(ImGui::RadioButton(TR("Grande (no centro)##box_mode"), *box.mode == 1))) {
                *box.mode = 1;
            }
            ImGui::EndDisabled();
            if (busy) {
                busyTooltip();
            }
        }

        ImGui::BeginDisabled(*box.mode != 0);
        ImGui::TextUnformatted(TR("Posição da caixa pequena"));
        {
            static constexpr const char *kPositions[] = {
                "Canto inferior esquerdo##box_pos", "Canto inferior direito##box_pos",
                "Canto superior esquerdo##box_pos", "Canto superior direito##box_pos",
                "Centro superior##box_pos",         "Centro inferior##box_pos",
            };
            // Two rows of three, lined up in columns
            if (ImGui::BeginTable("##box_positions", 3, ImGuiTableFlags_SizingFixedFit)) {
                for (int i = 0; i < 6; ++i) {
                    ImGui::TableNextColumn();
                    const bool busy = *other.show && *other.mode == 0 && *other.position == i;
                    ImGui::BeginDisabled(busy);
                    if (MakeDirty(ImGui::RadioButton(TR(kPositions[i]), *box.position == i))) {
                        *box.position = i;
                    }
                    ImGui::EndDisabled();
                    if (busy) {
                        busyTooltip();
                    }
                }
                ImGui::EndTable();
            }
        }
        ImGui::EndDisabled();

        ImGui::TextUnformatted(TR(secondsLabel));
        ImGui::SetNextItemWidth(ImGui::GetFontSize() * 18.0f);
        MakeDirty(ImGui::SliderInt("##box_seconds", box.seconds, 4, 8, "%d s", ImGuiSliderFlags_AlwaysClamp));
        ImGui::PopID();

        ImGui::EndDisabled();
        ImGui::Unindent();
    };

    drawBox("game_box", gameBox, profileBox, "Mostrar caixa",
            "Mostra a capa e o nome do jogo por alguns segundos quando ele é aberto", "Tempo da barra de carregamento",
            "Esta posição já está sendo usada pela caixa do perfil.\nMude a posição da caixa do perfil antes.");

    // -----------------------------------------------------------------------------------------------------------------
    // Visionmir: box with the profile in use, shown with the game box

    ImGui::PushFont(imguiData->fonts.sansSerif.bold, imguiData->fontSizes.large);
    ImGui::SeparatorText(TR("Mostrar perfil"));
    ImGui::PopFont();

    drawBox("profile_box", profileBox, gameBox, "Mostrar caixa do perfil",
            "Mostra a foto e o nome do perfil em uso por alguns segundos quando um jogo é aberto", "Tempo",
            "Esta posição já está sendo usada pela caixa do jogo.\nMude a posição da caixa do jogo antes.");

    // If both boxes ended up at the same place (e.g. one was just turned on), the profile box moves
    if (guiSettings.launchBox && guiSettings.profileBox) {
        if (guiSettings.launchBoxMode == 1 && guiSettings.profileBoxMode == 1) {
            guiSettings.profileBoxMode = 0;
            MakeDirty();
        }
        if (guiSettings.launchBoxMode == 0 && guiSettings.profileBoxMode == 0 &&
            guiSettings.launchBoxPosition == guiSettings.profileBoxPosition) {
            guiSettings.profileBoxPosition = (guiSettings.launchBoxPosition + 1) % 6;
            MakeDirty();
        }
    }

    // Empty space at the end, so the last option isn't stuck to the bottom of the window
    ImGui::Dummy(ImVec2(1.0f, ImGui::GetFontSize() * 2.5f));
}

} // namespace app::ui
