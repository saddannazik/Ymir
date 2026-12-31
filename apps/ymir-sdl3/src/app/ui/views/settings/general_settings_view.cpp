#include "general_settings_view.hpp"

#include <app/i18n.hpp>
#include <app/events/emu_event_factory.hpp>
#include <app/events/gui_event_factory.hpp>

#include <app/ui/widgets/common_widgets.hpp>

#include <app/imgui_data.hpp>

#include <misc/cpp/imgui_stdlib.h>

#include <util/math.hpp>
#include <util/sdl_file_dialog.hpp>

#include <fmt/std.h>

#include <SDL3/SDL_misc.h>

namespace app::ui {

GeneralSettingsView::GeneralSettingsView(SharedContext &context)
    : SettingsViewBase(context) {}

void GeneralSettingsView::Display() {
    const YmirImGuiData *imguiData = GetYmirImGuiData();
    auto &settings = GetSettings().general;
    auto &profile = m_context.profile;

    const float paddingWidth = ImGui::GetStyle().FramePadding.x;
    const float itemSpacingWidth = ImGui::GetStyle().ItemSpacing.x;
    const float fileSelectorButtonWidth = ImGui::CalcTextSize("...").x + paddingWidth * 2;
    const float clearButtonWidth = ImGui::CalcTextSize(TR("Limpar")).x + paddingWidth * 2;
    const float openButtonWidth = ImGui::CalcTextSize(TR("Abrir")).x + paddingWidth * 2;

    // -----------------------------------------------------------------------------------------------------------------

    // Visionmir: interface language
    ImGui::PushFont(imguiData->fonts.sansSerif.bold, imguiData->fontSizes.large);
    ImGui::SeparatorText(TR("Idioma"));
    ImGui::PopFont();
    {
        ImGui::AlignTextToFramePadding();
        ImGui::TextUnformatted(TR("Idioma do programa"));
        ImGui::SameLine();
        ImGui::SetNextItemWidth(ImGui::GetFontSize() * 14.0f);
        const int current = std::clamp(settings.language, 0, i18n::kNumLanguages - 1);
        if (ImGui::BeginCombo("##language", i18n::kLanguageNames[current])) {
            for (int n = 0; n < i18n::kNumLanguages; ++n) {
                if (ImGui::Selectable(i18n::kLanguageNames[n], n == current)) {
                    settings.language = n;
                    i18n::SetLanguage(static_cast<i18n::Language>(n));
                    MakeDirty();
                }
            }
            ImGui::EndCombo();
        }
        ImGui::PushTextWrapPos(0.0f);
        ImGui::TextDisabled("%s", TR("Muda na hora, sem reiniciar. As janelas de depuração ficam com os termos "
                                     "técnicos em inglês."));
        ImGui::PopTextWrapPos();
    }

    ImGui::PushFont(imguiData->fonts.sansSerif.bold, imguiData->fontSizes.large);
    ImGui::SeparatorText(TR("Desempenho"));
    ImGui::PopFont();

    if (MakeDirty(ImGui::Checkbox(TR("Aumentar a prioridade do programa"), &settings.boostProcessPriority))) {
        m_context.EnqueueEvent(events::gui::SetProcessPriority(settings.boostProcessPriority));
    }
    widgets::ExplanationTooltip(TR("Aumenta a prioridade do programa no Windows, o que pode reduzir travadinhas."));

    if (MakeDirty(ImGui::Checkbox(TR("Aumentar a prioridade da emulação"), &settings.boostEmuThreadPriority))) {
        m_context.EnqueueEvent(events::emu::SetThreadPriority(settings.boostEmuThreadPriority));
    }
    widgets::ExplanationTooltip(TR("Aumenta a prioridade da parte que roda a emulação, o que pode reduzir oscilações."));

    MakeDirty(ImGui::Checkbox(TR("Carregar o disco inteiro na memória"), &settings.preloadDiscImagesToRAM));
    widgets::ExplanationTooltip(
        TR("Copia a imagem de disco inteira para a memória RAM.\n"
        "Pode reduzir travadinhas se os jogos estiverem num disco lento ou na rede."));

    MakeDirty(ImGui::Checkbox(TR("Lembrar o último disco carregado"), &settings.rememberLastLoadedDisc));
    widgets::ExplanationTooltip(
        TR("Ligado, o Visionmir carrega sozinho o último jogo ao abrir, sem mostrar a biblioteca."));

    // -----------------------------------------------------------------------------------------------------------------

    ImGui::PushFont(imguiData->fonts.sansSerif.bold, imguiData->fontSizes.large);
    ImGui::SeparatorText(TR("Comportamento"));
    ImGui::PopFont();

    ImGui::TextUnformatted(TR("Velocidade da emulação"));
    widgets::ExplanationTooltip(
        TR("Você pode ajustar e alternar entre a velocidade principal e a alternativa a qualquer momento.\n"
        "A principal é a velocidade normal de jogo; a alternativa serve como câmera lenta ou avanço rápido limitado, mas use como preferir.\n"
        ""
        "Os valores padrão são 100% e 50%."));

    if (ImGui::BeginTable("emu_speed", 3, ImGuiTableFlags_SizingFixedFit)) {
        ImGui::TableNextRow();
        if (ImGui::TableNextColumn()) {
            if (MakeDirty(ImGui::RadioButton(TR("Principal##emu_speed"), !settings.useAltSpeed))) {
                settings.useAltSpeed = false;
            }
        }
        if (ImGui::TableNextColumn()) {
            double speed = settings.mainSpeedFactor.Get() * 100.0;
            const double kMin = 10.0;
            const double kMax = 500.0;
            ImGui::SetNextItemWidth(300.0f * imguiData->displayScale);
            if (MakeDirty(ImGui::SliderScalar("##main_emu_speed", ImGuiDataType_Double, &speed, &kMin, &kMax, "%.0lf%%",
                                              ImGuiSliderFlags_AlwaysClamp))) {
                settings.mainSpeedFactor = std::clamp(util::RoundToMultiple(speed * 0.01, 0.1), 0.1, 5.0);
            }
        }
        if (ImGui::TableNextColumn()) {
            if (MakeDirty(ImGui::Button(TR("Restaurar##main_emu_speed")))) {
                settings.mainSpeedFactor = 1.0;
            }
        }

        ImGui::TableNextRow();
        if (ImGui::TableNextColumn()) {
            if (MakeDirty(ImGui::RadioButton(TR("Alternativa##emu_speed"), settings.useAltSpeed))) {
                settings.useAltSpeed = true;
            }
        }
        if (ImGui::TableNextColumn()) {
            double speed = settings.altSpeedFactor.Get() * 100.0;
            const double kMin = 10.0;
            const double kMax = 500.0;
            ImGui::SetNextItemWidth(300.0f * imguiData->displayScale);
            if (MakeDirty(ImGui::SliderScalar("##alternate_emu_speed", ImGuiDataType_Double, &speed, &kMin, &kMax,
                                              "%.0lf%%", ImGuiSliderFlags_AlwaysClamp))) {
                settings.altSpeedFactor = std::clamp(util::RoundToMultiple(speed * 0.01, 0.1), 0.1, 5.0);
            }
        }
        if (ImGui::TableNextColumn()) {
            if (MakeDirty(ImGui::Button(TR("Restaurar##alt_emu_speed")))) {
                settings.altSpeedFactor = 0.5;
            }
        }

        ImGui::EndTable();
    }

    MakeDirty(ImGui::Checkbox(TR("Pausar quando a janela perder o foco"), &settings.pauseWhenUnfocused));
    widgets::ExplanationTooltip(
        TR("O jogo pausa quando você clica fora da janela e continua quando volta para ela.\n"
        "Pausas feitas por você continuam pausadas."));

    MakeDirty(ImGui::Checkbox(TR("Despausar ao carregar um disco"), &settings.unpauseOnDiscLoad));
    widgets::ExplanationTooltip(TR("O jogo começa a rodar assim que um disco é carregado."));

    MakeDirty(ImGui::Checkbox(TR("Abrir com a emulação pausada"), &settings.startPaused));
    widgets::ExplanationTooltip(TR("O Visionmir abre com a emulação pausada."));

    MakeDirty(ImGui::Checkbox(TR("Mostrar o jogo no Discord"), &settings.enableDiscordPresence));
    widgets::ExplanationTooltip(TR("Mostra o jogo atual no seu perfil do Discord enquanto o Visionmir estiver aberto."));

    // -----------------------------------------------------------------------------------------------------------------

    ImGui::PushFont(imguiData->fonts.sansSerif.bold, imguiData->fontSizes.large);
    ImGui::SeparatorText(TR("Atualizações do Ymir"));
    ImGui::PopFont();

#if Ymir_ENABLE_UPDATE_CHECKS
    MakeDirty(ImGui::Checkbox(TR("Procurar atualizações ao abrir"), &settings.checkForUpdates));
#endif
    MakeDirty(ImGui::Checkbox(TR("Incluir versões de desenvolvimento"), &settings.includeRollingBuilds));
    widgets::ExplanationTooltip(TR("Ligado, também avisa quando houver novas versões de desenvolvimento do Ymir."));
    if (ImGui::Button(TR("Procurar agora"))) {
        m_context.EnqueueEvent(events::gui::CheckForUpdates());
    }
    ImGui::TextUnformatted(TR("Versões mais recentes:"));
    if (ImGui::BeginTable("updates", 3, ImGuiTableFlags_SizingFixedFit)) {
        std::unique_lock lock{m_context.locks.updates};
        auto version = [&](const char *name, const std::optional<UpdateInfo> &ver) {
            ImGui::PushID(name);

            ImGui::TableNextRow();
            ImGui::TableNextColumn();
            ImGui::Text(TR("%s"), name);

            ImGui::TableNextColumn();
            if (ver) {
                if (m_context.updates.inProgress) {
                    ImGui::TextUnformatted(TR("Procurando..."));
                } else {
                    ImGui::Text(TR("%s"), ver->version.to_string().c_str());
                }
                ImGui::TableNextColumn();
                if (!ver->releaseNotesURL.empty()) {
                    if (ImGui::SmallButton(TR("Notas da versão"))) {
                        SDL_OpenURL(ver->releaseNotesURL.c_str());
                    }
                }
                if (!ver->downloadURL.empty()) {
                    if (!ver->releaseNotesURL.empty()) {
                        ImGui::SameLine();
                    }
                    if (ImGui::SmallButton(TR("Baixar"))) {
                        SDL_OpenURL(ver->downloadURL.c_str());
                    }
                }
            } else {
                ImGui::TextUnformatted(TR("Não verificado"));
            }

            ImGui::PopID();
        };
        version(TR("Estável"), m_context.updates.latestStable);
        version("Desenvolvimento", m_context.updates.latestRolling);

        ImGui::EndTable();
    }
    {
        std::unique_lock lock{m_context.locks.targetUpdate};
        if (m_context.targetUpdate) {
            ImGui::Text(TR("Atualização para v%s (canal %s) disponível."),
                        m_context.targetUpdate->info.version.to_string().c_str(),
                        (m_context.targetUpdate->channel == ReleaseChannel::Stable ? "stable" : "rolling"));
        } else {
            ImGui::TextUnformatted(TR("Você já está usando a versão mais recente."));
        }
    }

    // -----------------------------------------------------------------------------------------------------------------

    ImGui::PushFont(imguiData->fonts.sansSerif.bold, imguiData->fontSizes.large);
    ImGui::SeparatorText(TR("Capturas de tela"));
    ImGui::PopFont();

    MakeDirty(
        ImGui::SliderInt(TR("Escala das capturas"), &settings.screenshotScale, 1, 4, "%u", ImGuiSliderFlags_AlwaysClamp));
    widgets::ExplanationTooltip(TR("Define o tamanho em que as capturas de tela são salvas.\n"
                                "As capturas não distorcem a proporção e são ampliadas pixel a pixel, para preservar a imagem original do Saturn."
                                ""));

    const std::filesystem::path screenshotsPath = m_context.profile.GetPath(ProfilePath::Screenshots);
    ImGui::TextUnformatted(TR("As capturas são salvas em "));
    ImGui::SameLine(0, 0);
    if (ImGui::TextLink(fmt::format("{}", screenshotsPath).c_str())) {
        SDL_OpenURL(fmt::format("file:///{}", screenshotsPath).c_str());
    }

    // -----------------------------------------------------------------------------------------------------------------

    ImGui::PushFont(imguiData->fonts.sansSerif.bold, imguiData->fontSizes.large);
    ImGui::SeparatorText(TR("Voltar no tempo"));
    ImGui::PopFont();

    if (MakeDirty(ImGui::Checkbox(TR("Permitir voltar no tempo"), &settings.enableRewindBuffer))) {
        m_context.EnqueueEvent(events::gui::EnableRewindBuffer(settings.enableRewindBuffer));
    }
    widgets::ExplanationTooltip(TR("Permite voltar alguns momentos no jogo.\n"
                                "Usa mais memória e reduz um pouco o desempenho."));

    // TODO: rewind buffer size

    if (MakeDirty(ImGui::SliderInt(TR("Nível de compressão"), &settings.rewindCompressionLevel, 0, 16, "%d",
                                   ImGuiSliderFlags_AlwaysClamp))) {
        m_context.rewindBuffer.LZ4Accel = 1 << (16 - settings.rewindCompressionLevel);
    }
    widgets::ExplanationTooltip(TR("Equilibra compressão e velocidade.\n"
                                "Valores altos comprimem mais e usam menos memória.\n"
                                "Valores baixos comprimem mais rápido e melhoram o desempenho."));

    // -----------------------------------------------------------------------------------------------------------------

    ImGui::PushFont(imguiData->fonts.sansSerif.bold, imguiData->fontSizes.large);
    ImGui::SeparatorText(TR("Pastas do perfil"));
    ImGui::PopFont();

    const std::filesystem::path profileRoot = m_context.profile.GetPath(ProfilePath::Root);
    ImGui::TextUnformatted(TR("O perfil atual fica em "));
    ImGui::SameLine(0, 0);
    if (ImGui::TextLink(fmt::format("{}", profileRoot).c_str())) {
        SDL_OpenURL(fmt::format("file:///{}", profileRoot).c_str());
    }

    ImGui::TextUnformatted(TR("Usar outras pastas"));

    if (ImGui::BeginTable("path_overrides", 2, ImGuiTableFlags_SizingStretchProp)) {
        ImGui::TableSetupColumn(TR("Tipo"), ImGuiTableColumnFlags_WidthFixed);
        ImGui::TableSetupColumn(TR("Caminho"), ImGuiTableColumnFlags_WidthStretch);
        ImGui::TableHeadersRow();

        auto drawRow = [&](const char *name, ProfilePath profPath) {
            ImGui::TableNextRow();
            if (ImGui::TableNextColumn()) {
                ImGui::AlignTextToFramePadding();
                ImGui::TextUnformatted(TR(name));
            }
            if (ImGui::TableNextColumn()) {
                std::string label = fmt::format("##prof_path_override_{}", static_cast<uint32>(profPath));
                std::string imagePath = fmt::format("{}", profile.GetPathOverride(profPath));
                std::string currPath = fmt::format("{}", profile.GetPath(profPath));

                ImGui::SetNextItemWidth(
                    -(fileSelectorButtonWidth + clearButtonWidth + openButtonWidth + itemSpacingWidth * 3));
                if (MakeDirty(ImGui::InputTextWithHint(label.c_str(), currPath.c_str(), &imagePath,
                                                       ImGuiInputTextFlags_ElideLeft))) {
                    profile.SetPathOverride(profPath, std::u8string{imagePath.begin(), imagePath.end()});
                }
                ImGui::SameLine();
                if (ImGui::Button(fmt::format("...{}", label).c_str())) {
                    m_selectedProfPath = profPath;
                    m_context.EnqueueEvent(events::gui::SelectFolder({
                        .dialogTitle = fmt::format(fmt::runtime(TR("Selecione a pasta: {}")), TR(name)),
                        .defaultPath = m_context.profile.GetPath(profPath),
                        .userdata = this,
                        .callback =
                            util::WrapSingleSelectionCallback<&GeneralSettingsView::ProcessPathOverrideSelection,
                                                              &util::NoopCancelFileDialogCallback,
                                                              &GeneralSettingsView::ProcessPathOverrideSelectionError>,
                    }));
                }
                ImGui::SameLine();
                if (ImGui::Button(fmt::format("{}{}", TR("Limpar"), label).c_str())) {
                    profile.ClearOverridePath(profPath);
                }
                ImGui::SameLine();
                if (ImGui::Button(fmt::format("{}{}", TR("Abrir"), label).c_str())) {
                    auto path = m_context.profile.GetPath(profPath);
                    SDL_OpenURL(fmt::format("file:///{}", path).c_str());
                }
            }
        };

        drawRow("Imagens de BIOS (IPL)", ProfilePath::IPLROMImages);
        drawRow("Imagens de ROM do drive de CD", ProfilePath::CDBlockROMImages);
        drawRow("Imagens de ROM de cartucho", ProfilePath::ROMCartImages);
        drawRow(TR("Capas dos jogos"), ProfilePath::Covers);
        drawRow(TR("Saves (pasta principal)"), ProfilePath::BackupMemory);
        drawRow(TR("Memória interna do Saturn"), ProfilePath::InternalBackups);
        drawRow("Cartucho de RAM de backup", ProfilePath::CartridgeBackups);
        drawRow("Estados salvos", ProfilePath::SaveStates);
        drawRow("Saves exportados", ProfilePath::ExportedBackups);
        drawRow("Dados do programa", ProfilePath::PersistentState);
        drawRow(TR("Despejos de memória"), ProfilePath::Dumps);
        drawRow(TR("Capturas de tela"), ProfilePath::Screenshots);

        ImGui::EndTable();
    }
}

void GeneralSettingsView::ProcessPathOverrideSelection(void *userdata, std::filesystem::path file, int filter) {
    static_cast<GeneralSettingsView *>(userdata)->SelectPathOverride(file);
}

void GeneralSettingsView::ProcessPathOverrideSelectionError(void *userdata, const char *message, int filter) {
    static_cast<GeneralSettingsView *>(userdata)->ShowPathOverrideSelectionError(message);
}

void GeneralSettingsView::SelectPathOverride(std::filesystem::path file) {
    if (std::filesystem::is_directory(file)) {
        m_context.profile.SetPathOverride(m_selectedProfPath, file);
        MakeDirty();
    }
}

void GeneralSettingsView::ShowPathOverrideSelectionError(const char *message) {
    m_context.EnqueueEvent(events::gui::ShowError(fmt::format(fmt::runtime(TR("Não foi possível abrir a pasta: {}")), message)));
}

} // namespace app::ui
