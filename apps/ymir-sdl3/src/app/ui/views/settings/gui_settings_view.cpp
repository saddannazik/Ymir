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

    // Visionmir: box with the cover and the name of the game when it's opened
    ImGui::AlignTextToFramePadding();
    ImGui::TextUnformatted(TR("Ao abrir um jogo:"));
    ImGui::SameLine();
    if (MakeDirty(ImGui::RadioButton(TR("Caixa no canto##launch_splash"), guiSettings.launchSplash == 0))) {
        guiSettings.launchSplash = 0;
    }
    ImGui::SameLine();
    if (MakeDirty(ImGui::RadioButton(TR("Caixa no centro##launch_splash"), guiSettings.launchSplash == 1))) {
        guiSettings.launchSplash = 1;
    }
    ImGui::SameLine();
    if (MakeDirty(ImGui::RadioButton(TR("Não mostrar##launch_splash"), guiSettings.launchSplash == 2))) {
        guiSettings.launchSplash = 2;
    }
    widgets::ExplanationTooltip(TR("Mostra a capa e o nome do jogo por alguns segundos quando ele é aberto"));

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
}

} // namespace app::ui
