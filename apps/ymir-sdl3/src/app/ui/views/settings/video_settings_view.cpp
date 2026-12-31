#include "video_settings_view.hpp"

#include <app/i18n.hpp>
#include <app/events/gui_event_factory.hpp>

#include <app/ui/widgets/common_widgets.hpp>
#include <app/ui/widgets/settings_widgets.hpp>

#include <app/imgui_data.hpp>

#include <ymir/version.hpp>

namespace app::ui {

VideoSettingsView::VideoSettingsView(SharedContext &context)
    : SettingsViewBase(context) {}

void VideoSettingsView::Display() {
    const YmirImGuiData *imguiData = GetYmirImGuiData();
    auto &settings = GetSettings().video;

    // -----------------------------------------------------------------------------------------------------------------

    ImGui::PushFont(imguiData->fonts.sansSerif.bold, imguiData->fontSizes.large);
    ImGui::SeparatorText(TR("Geral"));
    ImGui::PopFont();

    // TODO: don't apply these settings immediately:
    // - graphics backend
    // - graphics adapter
    // show the current state, an Apply button to apply them at once, and a Revert button to copy the current settings
    // back to the temporary state.

    widgets::settings::video::GraphicsBackendCombo(m_context);
    widgets::settings::video::GraphicsAdapterCombo(m_context);
    widgets::settings::video::UseHardwareAcceleration(m_context);
    ImGui::TextColored(
        imguiData->colors.notice,
        TR("A aceleração por hardware ainda está em desenvolvimento. Podem aparecer bugs, falhas gráficas e problemas de desempenho.\n"
        "No momento, só o Direct3D 12 é suportado. Os outros sistemas de vídeo virão no futuro."));

    // -----------------------------------------------------------------------------------------------------------------

    ImGui::PushFont(imguiData->fonts.sansSerif.bold, imguiData->fontSizes.large);
    ImGui::SeparatorText(TR("Renderizador por software"));
    ImGui::PopFont();

    widgets::settings::video::swrenderer::ThreadedVDP(m_context);

    // -----------------------------------------------------------------------------------------------------------------

    ImGui::PushFont(imguiData->fonts.sansSerif.bold, imguiData->fontSizes.large);
    ImGui::SeparatorText(TR("Melhorias"));
    ImGui::PopFont();

    widgets::settings::video::enhancements::Deinterlace(m_context);
    widgets::settings::video::enhancements::TransparentMeshes(m_context);

    // -----------------------------------------------------------------------------------------------------------------

    ImGui::PushFont(imguiData->fonts.sansSerif.bold, imguiData->fontSizes.large);
    ImGui::SeparatorText(TR("Filtros de imagem"));
    ImGui::PopFont();

    // Visionmir: visual upscale filter
    {
        ImGui::AlignTextToFramePadding();
        ImGui::TextUnformatted(TR("Filtro:"));
        static constexpr const char *kFilters[] = {"Nenhum##image_filter", "Nítido##image_filter",
                                                   "Suave##image_filter", "CRT##image_filter"};
        for (int i = 0; i < 4; ++i) {
            ImGui::SameLine();
            if (MakeDirty(ImGui::RadioButton(TR(kFilters[i]), settings.imageFilter == i))) {
                settings.imageFilter = i;
            }
        }
        widgets::ExplanationTooltip(TR("Nítido: pixels grandes, sem borrar.\n"
                                       "Suave: imagem lisa, sem os degraus dos pixels.\n"
                                       "CRT: listras finas de uma TV de tubo (combina com as scanlines).\n"
                                       "As mudanças aparecem na hora."));
        ImGui::Spacing();
    }

    {
        auto &scanlines = settings.scanlines;

        MakeDirty(ImGui::Checkbox(TR("Ativar scanlines"), &scanlines.enabled));
        widgets::ExplanationTooltip(TR("Desenha linhas escuras entre as linhas horizontais do Saturn, como numa TV de tubo (CRT).\n"
                                    "As mudanças aparecem na hora."));

        ImGui::BeginDisabled(!scanlines.enabled);

        // Sliders show percentages; settings store 0.0 to 1.0
        float intensity = scanlines.intensity * 100.0f;
        if (MakeDirty(ImGui::SliderFloat(TR("Intensidade"), &intensity, 0.0f, 100.0f, "%.0f%%",
                                         ImGuiSliderFlags_AlwaysClamp))) {
            scanlines.intensity = intensity / 100.0f;
        }
        widgets::ExplanationTooltip(TR("O quanto as linhas escurecem a imagem."));

        float thickness = scanlines.thickness * 100.0f;
        if (MakeDirty(ImGui::SliderFloat(TR("Espessura"), &thickness, 10.0f, 90.0f, "%.0f%%",
                                         ImGuiSliderFlags_AlwaysClamp))) {
            scanlines.thickness = thickness / 100.0f;
        }
        widgets::ExplanationTooltip(TR("Quanto de cada linha do Saturn fica coberto pela faixa escura."));

        float softness = scanlines.softness * 100.0f;
        if (MakeDirty(ImGui::SliderFloat(TR("Suavidade"), &softness, 0.0f, 100.0f, "%.0f%%",
                                         ImGuiSliderFlags_AlwaysClamp))) {
            scanlines.softness = softness / 100.0f;
        }
        widgets::ExplanationTooltip(TR("0% deixa as linhas bem marcadas; 100% esfumaça as bordas de cada linha.\n"
                                    "Tem pouco efeito quando a janela é pequena."));

        if (MakeDirty(ImGui::Button(TR("Restaurar padrão##scanlines")))) {
            scanlines.intensity = 0.5f;
            scanlines.thickness = 0.5f;
            scanlines.softness = 0.5f;
        }

        ImGui::EndDisabled();
    }

    // Visionmir: brightness and contrast, to make up for filters that darken the image
    {
        ImGui::Spacing();
        ImGui::TextUnformatted(TR("Ajuste da imagem"));
        ImGui::SameLine();
        ImGui::TextDisabled("%s", TR("(para compensar se a imagem escurecer)"));

        float brightness = settings.brightness * 100.0f;
        if (MakeDirty(ImGui::SliderFloat(TR("Brilho"), &brightness, 50.0f, 150.0f, "%.0f%%",
                                         ImGuiSliderFlags_AlwaysClamp))) {
            settings.brightness = brightness / 100.0f;
        }
        float contrast = settings.contrast * 100.0f;
        if (MakeDirty(ImGui::SliderFloat(TR("Contraste"), &contrast, 50.0f, 150.0f, "%.0f%%",
                                         ImGuiSliderFlags_AlwaysClamp))) {
            settings.contrast = contrast / 100.0f;
        }
        widgets::ExplanationTooltip(TR("Vale com o renderizador por software (o padrão)."));
        if (MakeDirty(ImGui::Button(TR("Restaurar brilho e contraste")))) {
            settings.brightness = 1.0f;
            settings.contrast = 1.0f;
        }
    }

    // -----------------------------------------------------------------------------------------------------------------

    ImGui::PushFont(imguiData->fonts.sansSerif.bold, imguiData->fontSizes.large);
    ImGui::SeparatorText(TR("Tela"));
    ImGui::PopFont();

    MakeDirty(ImGui::Checkbox(TR("Forçar escala inteira"), &settings.forceIntegerScaling));
    MakeDirty(ImGui::Checkbox(TR("Forçar proporção"), &settings.forceAspectRatio));
    widgets::ExplanationTooltip(TR("Desligado, usa pixels quadrados."));
    ImGui::SameLine();
    if (MakeDirty(ImGui::Button("4:3"))) {
        settings.forcedAspect = {4, 3};
    }
    ImGui::SameLine();
    if (MakeDirty(ImGui::Button("3:2"))) {
        settings.forcedAspect = {3, 2};
    }
    ImGui::SameLine();
    if (MakeDirty(ImGui::Button("16:10"))) {
        settings.forcedAspect = {16, 10};
    }
    ImGui::SameLine();
    if (MakeDirty(ImGui::Button("16:9"))) {
        settings.forcedAspect = {16, 9};
    }
    // TODO: aspect ratio selector? slider?

    widgets::settings::video::DisplayRotation(m_context);

    ImGui::Separator();

    MakeDirty(ImGui::Checkbox(TR("Ajustar janela à imagem automaticamente"), &settings.autoResizeWindow));
    widgets::ExplanationTooltip(TR("Com a proporção forçada desligada, ajusta e centraliza a janela sempre que a resolução da imagem muda."
                                ""));
    ImGui::SameLine();
    if (settings.displayVideoOutputInWindow) {
        ImGui::BeginDisabled();
    }
    if (MakeDirty(ImGui::Button(TR("Ajustar agora")))) {
        m_context.EnqueueEvent(events::gui::FitWindowToScreen());
    }
    if (settings.displayVideoOutputInWindow) {
        ImGui::EndDisabled();
    }

    if (MakeDirty(ImGui::Checkbox(TR("Vídeo em janela separada"), &settings.displayVideoOutputInWindow))) {
        m_context.EnqueueEvent(events::gui::FitWindowToScreen());
    }
    widgets::ExplanationTooltip(TR("Mostra a imagem do jogo numa janela própria.\n"
                                "Útil junto com as janelas de depuração."));

    ImGui::Separator();

    bool fullScreen = settings.fullScreen.Get();
    if (MakeDirty(ImGui::Checkbox(TR("Tela cheia"), &fullScreen))) {
        settings.fullScreen = fullScreen;
    }
    MakeDirty(ImGui::Checkbox(TR("Sempre abrir jogos em tela cheia"), &settings.alwaysFullScreenOnGame));
    widgets::ExplanationTooltip(TR("Se marcado: o jogo sempre abrirá em tela cheia"));

    MakeDirty(ImGui::Checkbox(TR("Clique duplo para alternar a tela cheia"), &settings.doubleClickToFullScreen));
    widgets::ExplanationTooltip(TR("Esta opção não funciona com Virtua Gun ou Shuttle Mouse."));

    auto formatDisplay = [&](SDL_DisplayID id) -> std::string {
        if (m_context.display.list.contains(id)) {
            const auto &display = m_context.display.list.at(id);
            return fmt::format("{} [{}x{}]", display.name, display.bounds.x, display.bounds.y);
        }
        const SDL_DisplayID currDisplayID = SDL_GetDisplayForWindow(m_context.screen.window);
        SDL_Rect bounds{};
        if (SDL_GetDisplayBounds(currDisplayID, &bounds)) {
            return fmt::format("Monitor atual - {} [{}x{}]", SDL_GetDisplayName(currDisplayID), bounds.x, bounds.y);
        }
        return fmt::format("Monitor atual - {} [?x?]", SDL_GetDisplayName(currDisplayID));
    };

    auto formatMode = [&](const display::DisplayMode &mode) -> std::string {
        if (mode.IsValid()) {
            const auto *pixelFormat = SDL_GetPixelFormatDetails(mode.pixelFormat);
            return fmt::format("{}x{} {}bpp {} Hz", mode.width, mode.height, pixelFormat->bits_per_pixel,
                               mode.refreshRate);
        }
        const SDL_DisplayMode *desktopMode = SDL_GetDesktopDisplayMode(m_context.GetSelectedDisplay());
        const SDL_PixelFormatDetails *pixelFormat = SDL_GetPixelFormatDetails(desktopMode->format);
        return fmt::format(fmt::runtime(TR("Resolução da área de trabalho - {}x{} {}bpp {} Hz")), desktopMode->w, desktopMode->h,
                           pixelFormat->bits_per_pixel, desktopMode->refresh_rate);
    };

    if (ImGui::BeginCombo(TR("Monitor da tela cheia"), formatDisplay(m_context.display.id).c_str())) {
        auto entry = [&](SDL_DisplayID id) {
            if (MakeDirty(ImGui::Selectable(formatDisplay(id).c_str(), m_context.display.id == id))) {
                if (m_context.display.id != id) {
                    m_context.display.id = id;

                    const char *displayName = SDL_GetDisplayName(id);
                    settings.fullScreenDisplay.name = displayName != nullptr ? displayName : "";
                    SDL_Rect bounds{};
                    if (SDL_GetDisplayBounds(id, &bounds)) {
                        settings.fullScreenDisplay.bounds.x = bounds.x;
                        settings.fullScreenDisplay.bounds.y = bounds.y;
                    } else {
                        settings.fullScreenDisplay.bounds.x = 0;
                        settings.fullScreenDisplay.bounds.y = 0;
                    }

                    // Revert to desktop resolution when switching displays
                    settings.fullScreenMode = {};

                    m_context.EnqueueEvent(events::gui::ApplyFullscreenMode());
                }
            }
        };

        entry(0);
        for (const auto &[id, _] : m_context.display.list) {
            entry(id);
        }
        ImGui::EndCombo();
    }
    widgets::ExplanationTooltip(
        TR("Escolhe o monitor usado ao entrar em tela cheia.\n"
        "\n"
        "Os números entre [colchetes] indicam a posição de cada monitor quando há mais de um. [0x0] é o monitor "
        "principal.\n"
        "\n"
        "A opção \"Monitor atual\" usa o monitor onde a janela do Visionmir está."));

    if (ImGui::BeginCombo(TR("Resolução da tela cheia"),
                          settings.borderlessFullScreen ? TR("Tela cheia sem bordas")
                                                        : formatMode(settings.fullScreenMode).c_str(),
                          ImGuiComboFlags_HeightLarge)) {
        auto entry = [&](const display::DisplayMode &mode) {
            if (MakeDirty(ImGui::Selectable(formatMode(mode).c_str(),
                                            !settings.borderlessFullScreen && settings.fullScreenMode == mode))) {
                if (settings.fullScreenMode != mode || settings.borderlessFullScreen) {
                    settings.borderlessFullScreen = false;
                    settings.fullScreenMode = mode;

                    m_context.EnqueueEvent(events::gui::ApplyFullscreenMode());
                }
            }
        };

        if (MakeDirty(ImGui::Selectable(TR("Tela cheia sem bordas"), settings.borderlessFullScreen))) {
            if (!settings.borderlessFullScreen) {
                settings.borderlessFullScreen = true;
                settings.fullScreenMode = {};

                m_context.EnqueueEvent(events::gui::ApplyFullscreenMode());
            }
        }

        entry({});

        const SDL_DisplayID selectedDisplay =
            m_context.display.id != 0 ? m_context.display.id : SDL_GetDisplayForWindow(m_context.screen.window);
        const auto &info = m_context.display.list.at(selectedDisplay);
        for (const auto &mode : info.modes) {
            entry(mode);
        }
        ImGui::EndCombo();
    }
    widgets::ExplanationTooltip(TR("Escolhe a resolução usada ao entrar em tela cheia.\n"
                                "\n"
                                "Todas as opções, menos \"Tela cheia sem bordas\", são modos exclusivos.\n"
                                "\n"
                                "Esta opção volta ao padrão quando o monitor é trocado ou removido, ou ao usar o monitor atual e mover a janela entre monitores."
                                ""));

    ImGui::Separator();

    MakeDirty(ImGui::Checkbox(TR("Sincronizar vídeo em modo janela"), &settings.syncInWindowedMode));
    widgets::ExplanationTooltip(
        TR("Ligado, sincroniza a interface com a imagem do emulador em modo janela.\n"
        "Deixa a imagem bem mais fluida, mas pode deixar a interface mais lenta."));

    MakeDirty(ImGui::Checkbox(TR("Sincronizar vídeo em tela cheia"), &settings.syncInFullscreenMode));
    widgets::ExplanationTooltip(
        TR("Ligado, sincroniza a interface com a imagem do emulador em tela cheia.\n"
        "Deixa a imagem bem mais fluida, mas pode deixar a interface mais lenta."));

    MakeDirty(
        ImGui::Checkbox(TR("Usar a taxa de atualização total ao sincronizar"), &settings.useFullRefreshRateWithVideoSync));
    widgets::ExplanationTooltip(
        TR("Ligado, durante a sincronização a interface roda no maior múltiplo inteiro da taxa do emulador que não passe da taxa do seu monitor.\n"
        ""
        "Desligado, a interface fica limitada à taxa de quadros do emulador.\n"
        "Ligar pode reduzir um pouco o atraso dos controles em monitores de alta taxa de atualização.\n"
        "\n"
        "ATENÇÃO: antes de ligar, desligue as opções \"Sincronizar vídeo\" acima e confira se a taxa da interface bate com a do seu monitor. "
        "Se ela estiver limitada a um valor menor que a do monitor (por exemplo, 60 fps num monitor de 120 Hz), "
        "ligar esta opção vai "
        "deixar a emulação bem mais lenta."));

    MakeDirty(ImGui::Checkbox(TR("Reduzir atraso em monitores de taxa baixa"), &settings.reduceLatency));
    widgets::ExplanationTooltip(
        TR("Define qual quadro aparece quando o emulador gera mais quadros do que o monitor consegue mostrar:\n"
        ""
        "- Ligado: mostra o quadro mais recente. Reduz um pouco o atraso percebido nos controles.\n"
        "- Desligado: mostra o primeiro quadro desde a última atualização. Melhora um pouco o desempenho, "
        "porque evita algumas cópias de imagem.\n"
        "\n"
        "Não faz efeito se o monitor tiver taxa maior que a do emulador."));
}

} // namespace app::ui
