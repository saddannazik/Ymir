#include "tweaks_settings_view.hpp"

#include <app/i18n.hpp>
#include <app/ui/widgets/settings_widgets.hpp>

#include <app/events/emu_event_factory.hpp>

#include <app/imgui_data.hpp>

#include <misc/cpp/imgui_stdlib.h>

#include <SDL3/SDL_clipboard.h>

namespace app::ui {

TweaksSettingsView::TweaksSettingsView(SharedContext &context)
    : SettingsViewBase(context) {}

void TweaksSettingsView::Display() {
    const YmirImGuiData *imguiData = GetYmirImGuiData();
    const float availWidth = ImGui::GetCursorPosX() + ImGui::GetContentRegionAvail().x;

    ImGui::PushTextWrapPos(availWidth);
    ImGui::TextUnformatted(TR("As opções desta seção afetam a precisão da emulação.\n"
                           "Se algum jogo apresentar problemas, experimente as predefinições recomendadas ou de máxima qualidade, precisão ou compatibilidade abaixo.\n"
                           ""
                           "As predefinições de desempenho podem causar problemas em alguns jogos.\n"
                           "Ao relatar um problema ao Ymir, inclua esta lista (ela fica em inglês de propósito):"));
    ImGui::PopTextWrapPos();

    std::string tweaksList{};
    {
        auto checkbox = [](const char *name, bool value) { return fmt::format("[{}] {}", (value ? 'x' : ' '), name); };

        auto &settings = GetSettings();

        auto &enhancements = settings.video.enhancements;
        auto &swRenderer = settings.video.swRenderer;

        fmt::memory_buffer buf{};
        auto inserter = std::back_inserter(buf);

        // =============================================================================================================

        fmt::format_to(inserter, "## General settings\n");

        // -------------------------------------------------------------------------------------------------------------
        // Video

        fmt::format_to(inserter, "### Video\n");
        fmt::format_to(inserter, "- Graphics backend: {}\n", gfx::GraphicsBackendName(settings.video.graphicsBackend));

        // =============================================================================================================

        fmt::format_to(inserter, "## Enhancements\n");

        // -------------------------------------------------------------------------------------------------------------
        // Video

        fmt::format_to(inserter, "### Video\n");
        fmt::format_to(inserter, "- {}\n", checkbox("Deinterlace", enhancements.deinterlace));
        fmt::format_to(inserter, "- {}\n", checkbox("Transparent meshes", enhancements.transparentMeshes));

        // =============================================================================================================

        fmt::format_to(inserter, "## Accuracy settings\n");

        // -------------------------------------------------------------------------------------------------------------
        // SH-2

        fmt::format_to(inserter, "### SH-2\n");
        fmt::format_to(inserter, "- {}\n", checkbox("Emulate SH-2 cache", settings.system.emulateSH2Cache));
        fmt::format_to(inserter, "- SH-2 clock factor: {}%\n", settings.system.sh2ClockFactor.Get());

        // -------------------------------------------------------------------------------------------------------------
        // Audio

        auto interpMode = [](ymir::core::config::audio::SampleInterpolationMode mode) {
            using enum ymir::core::config::audio::SampleInterpolationMode;
            switch (mode) {
            case NearestNeighbor: return "Nearest neighbor";
            case Linear: return "Linear";
            default: return "(invalid setting)";
            }
        };

        fmt::format_to(inserter, "### Audio\n");
        fmt::format_to(inserter, "- Interpolation mode: {}\n", interpMode(settings.audio.interpolation.Get()));
        fmt::format_to(inserter, "- Emulation step granularity: {}\n",
                       widgets::settings::audio::StepGranularityToString(settings.audio.stepGranularity.Get()));

        // -------------------------------------------------------------------------------------------------------------
        // CD Block

        fmt::format_to(inserter, "### drive de CD\n");
        fmt::format_to(inserter, "- {}\n", checkbox("Use low level drive de CD emulation", settings.cdblock.useLLE));
        fmt::format_to(inserter, "- CD read speed: {}x\n", settings.cdblock.readSpeedFactor.Get());

        // =============================================================================================================

        fmt::format_to(inserter, "## Performance settings\n");

        // -------------------------------------------------------------------------------------------------------------
        // Video

        fmt::format_to(inserter, "### Video\n");
        fmt::format_to(inserter, "- {}\n", checkbox("Threaded VDP1 rendering", swRenderer.threadedVDP1.Get()));
        fmt::format_to(inserter, "- {}\n", checkbox("Threaded VDP2 rendering", swRenderer.threadedVDP2.Get()));
        fmt::format_to(
            inserter, "  - {}\n",
            checkbox("Use dedicated thread for deinterlaced rendering", swRenderer.threadedDeinterlacer.Get()));
        fmt::format_to(inserter, "- {}\n",
                       checkbox("Hardware VDP rendering", settings.video.useHardwareAcceleration.Get()));

        // -------------------------------------------------------------------------------------------------------------
        // Audio

        fmt::format_to(inserter, "### Audio\n");
        fmt::format_to(inserter, "- {}\n", checkbox("Threaded SCSP and sound CPU", settings.audio.threadedSCSP.Get()));

        // =============================================================================================================

        tweaksList = fmt::to_string(buf);
    }

    ImGui::PushFont(imguiData->fonts.monospace.regular, imguiData->fontSizes.medium);
    ImGui::InputTextMultiline("##tweaks_list", &tweaksList, ImVec2(availWidth, 0),
                              ImGuiInputTextFlags_ReadOnly | ImGuiInputTextFlags_AutoSelectAll);
    ImGui::PopFont();
    if (ImGui::Button(TR("Copiar"))) {
        SDL_SetClipboardText(tweaksList.c_str());
    }

    DisplayEnhancements();
    DisplayAccuracyOptions();
    DisplayPerformanceOptions();
}

void TweaksSettingsView::DisplayEnhancements() {
    const YmirImGuiData *imguiData = GetYmirImGuiData();
    auto &settings = GetSettings();

    ImGui::PushFont(imguiData->fonts.sansSerif.bold, imguiData->fontSizes.xlarge);
    ImGui::SeparatorText(TR("Melhorias"));
    ImGui::PopFont();

    ImGui::AlignTextToFramePadding();
    ImGui::TextUnformatted(TR("Predefinições:"));
    ImGui::SameLine();
    if (MakeDirty(ImGui::Button(TR("Recomendada##enhancements")))) {
        settings.video.enhancements.deinterlace = false;
        settings.video.enhancements.transparentMeshes = true;
    }
    if (ImGui::BeginItemTooltip()) {
        ImGui::TextUnformatted(
            TR("Bom equilíbrio entre qualidade e desempenho, sem prejudicar a compatibilidade."));
        ImGui::EndTooltip();
    }

    ImGui::SameLine();
    if (MakeDirty(ImGui::Button(TR("Máxima qualidade##enhancements")))) {
        settings.video.enhancements.deinterlace = true;
        settings.video.enhancements.transparentMeshes = true;
    }
    if (ImGui::BeginItemTooltip()) {
        ImGui::TextUnformatted(TR("Prioriza a qualidade, sem se preocupar com o desempenho."));
        ImGui::EndTooltip();
    }

    ImGui::SameLine();
    if (MakeDirty(ImGui::Button(TR("Máximo desempenho##enhancements")))) {
        settings.video.enhancements.deinterlace = false;
        settings.video.enhancements.transparentMeshes = false;
    }
    if (ImGui::BeginItemTooltip()) {
        ImGui::TextUnformatted(TR("Prioriza o desempenho, sem se preocupar com a qualidade."));
        ImGui::EndTooltip();
    }

    // -----------------------------------------------------------------------------------------------------------------

    ImGui::PushFont(imguiData->fonts.sansSerif.bold, imguiData->fontSizes.large);
    ImGui::SeparatorText(TR("Vídeo"));
    ImGui::PopFont();

    widgets::settings::video::enhancements::Deinterlace(m_context);
    widgets::settings::video::enhancements::TransparentMeshes(m_context);
}

void TweaksSettingsView::DisplayAccuracyOptions() {
    const YmirImGuiData *imguiData = GetYmirImGuiData();
    auto &settings = GetSettings();

    ImGui::PushFont(imguiData->fonts.sansSerif.bold, imguiData->fontSizes.xlarge);
    ImGui::SeparatorText(TR("Precisão"));
    ImGui::PopFont();

    ImGui::AlignTextToFramePadding();
    ImGui::TextUnformatted(TR("Predefinições:"));
    ImGui::SameLine();
    if (MakeDirty(ImGui::Button(TR("Recomendada##accuracy")))) {
        m_context.EnqueueEvent(events::emu::SetEmulateSH2Cache(false));

        settings.system.emulateSH2Cache = false;
        settings.system.sh2ClockFactor = config_defaults::system::kDefaultSH2ClockFactor;

        settings.audio.interpolation = ymir::core::config::audio::SampleInterpolationMode::Linear;
        settings.audio.stepGranularity = 0;

        settings.cdblock.readSpeedFactor = 2;
        settings.cdblock.useLLE = false;
        m_context.EnqueueEvent(events::emu::SetCDBlockLLE(false));
    }
    if (ImGui::BeginItemTooltip()) {
        ImGui::TextUnformatted(
            TR("Bom equilíbrio entre precisão e desempenho, sem prejudicar a compatibilidade."));
        ImGui::EndTooltip();
    }

    ImGui::SameLine();
    if (MakeDirty(ImGui::Button(TR("Máxima precisão##accuracy")))) {
        m_context.EnqueueEvent(events::emu::SetEmulateSH2Cache(true));

        settings.system.emulateSH2Cache = true;
        settings.system.sh2ClockFactor = config_defaults::system::kDefaultSH2ClockFactor;

        settings.audio.interpolation = ymir::core::config::audio::SampleInterpolationMode::Linear;
        settings.audio.stepGranularity = 5;

        const bool hasCDBlockROMs = [&] {
            std::unique_lock lock{m_context.locks.romManager};
            return !m_context.romManager.GetCDBlockROMs().empty();
        }();
        settings.cdblock.readSpeedFactor = 2;
        settings.cdblock.useLLE = hasCDBlockROMs;
        m_context.EnqueueEvent(events::emu::SetCDBlockLLE(hasCDBlockROMs));
    }
    if (ImGui::BeginItemTooltip()) {
        ImGui::TextUnformatted(TR("Prioriza a precisão, sem se preocupar com o desempenho."));
        ImGui::EndTooltip();
    }

    ImGui::SameLine();
    if (MakeDirty(ImGui::Button(TR("Máximo desempenho##accuracy")))) {
        m_context.EnqueueEvent(events::emu::SetEmulateSH2Cache(false));

        settings.system.emulateSH2Cache = false;
        settings.system.sh2ClockFactor = config_defaults::system::kDefaultSH2ClockFactor;

        settings.audio.interpolation = ymir::core::config::audio::SampleInterpolationMode::Linear;
        settings.audio.stepGranularity = 0;

        settings.cdblock.readSpeedFactor = 200;
        settings.cdblock.useLLE = false;
        m_context.EnqueueEvent(events::emu::SetCDBlockLLE(false));
    }
    if (ImGui::BeginItemTooltip()) {
        ImGui::TextUnformatted(TR("Prioriza o desempenho, sem se preocupar com a precisão.\n"
                               "Reduz a compatibilidade com alguns jogos."));
        ImGui::EndTooltip();
    }

    // -----------------------------------------------------------------------------------------------------------------

    ImGui::PushFont(imguiData->fonts.sansSerif.bold, imguiData->fontSizes.large);
    ImGui::SeparatorText(TR("SH-2"));
    ImGui::PopFont();

    widgets::settings::system::EmulateSH2Cache(m_context);
    widgets::settings::system::SH2ClockFactor(m_context);

    // -----------------------------------------------------------------------------------------------------------------

    ImGui::PushFont(imguiData->fonts.sansSerif.bold, imguiData->fontSizes.large);
    ImGui::SeparatorText(TR("Áudio"));
    ImGui::PopFont();

    widgets::settings::audio::InterpolationMode(m_context);
    widgets::settings::audio::StepGranularity(m_context);

    // -----------------------------------------------------------------------------------------------------------------

    ImGui::PushFont(imguiData->fonts.sansSerif.bold, imguiData->fontSizes.large);
    ImGui::SeparatorText(TR("Drive de CD"));
    ImGui::PopFont();

    widgets::settings::cdblock::CDBlockLLE(m_context);
    widgets::settings::cdblock::CDReadSpeed(m_context);
}

void TweaksSettingsView::DisplayPerformanceOptions() {
    const YmirImGuiData *imguiData = GetYmirImGuiData();
    auto &settings = GetSettings();

    ImGui::PushFont(imguiData->fonts.sansSerif.bold, imguiData->fontSizes.xlarge);
    ImGui::SeparatorText(TR("Desempenho"));
    ImGui::PopFont();

    ImGui::AlignTextToFramePadding();
    ImGui::TextUnformatted(TR("Predefinições:"));
    ImGui::SameLine();
    if (MakeDirty(ImGui::Button(TR("Recomendada##performance")))) {
        m_context.EnqueueEvent(events::emu::EnableThreadedVDP1(true));
        m_context.EnqueueEvent(events::emu::EnableThreadedVDP2(true));
        m_context.EnqueueEvent(events::emu::EnableThreadedDeinterlacer(true));
        m_context.EnqueueEvent(events::emu::EnableThreadedSCSP(true));
    }
    if (ImGui::BeginItemTooltip()) {
        ImGui::TextUnformatted(TR("Bom equilíbrio entre compatibilidade e desempenho."));
        ImGui::EndTooltip();
    }

    ImGui::SameLine();
    if (MakeDirty(ImGui::Button(TR("Máxima compatibilidade##performance")))) {
        m_context.EnqueueEvent(events::emu::EnableThreadedVDP1(false));
        m_context.EnqueueEvent(events::emu::EnableThreadedVDP2(true));
        m_context.EnqueueEvent(events::emu::EnableThreadedDeinterlacer(true));
        m_context.EnqueueEvent(events::emu::EnableThreadedSCSP(false));
    }
    if (ImGui::BeginItemTooltip()) {
        ImGui::TextUnformatted(TR("Prioriza a compatibilidade, sem se preocupar com o desempenho."));
        ImGui::EndTooltip();
    }

    ImGui::SameLine();
    if (MakeDirty(ImGui::Button(TR("Máximo desempenho##performance")))) {
        m_context.EnqueueEvent(events::emu::EnableThreadedVDP1(true));
        m_context.EnqueueEvent(events::emu::EnableThreadedVDP2(true));
        m_context.EnqueueEvent(events::emu::EnableThreadedDeinterlacer(true));
        m_context.EnqueueEvent(events::emu::EnableThreadedSCSP(true));
    }
    if (ImGui::BeginItemTooltip()) {
        ImGui::TextUnformatted(TR("Prioriza o desempenho, sem se preocupar com a precisão.\n"
                               "Reduz a compatibilidade com alguns jogos."));
        ImGui::EndTooltip();
    }

    // -----------------------------------------------------------------------------------------------------------------

    ImGui::PushFont(imguiData->fonts.sansSerif.bold, imguiData->fontSizes.large);
    ImGui::SeparatorText(TR("Vídeo"));
    ImGui::PopFont();

    ImGui::PushFont(imguiData->fonts.sansSerif.bold, imguiData->fontSizes.medium);
    ImGui::SeparatorText(TR("Renderizador por software"));
    ImGui::PopFont();

    widgets::settings::video::swrenderer::ThreadedVDP(m_context);

    ImGui::PushFont(imguiData->fonts.sansSerif.bold, imguiData->fontSizes.medium);
    ImGui::SeparatorText(TR("Renderizador por hardware"));
    ImGui::PopFont();

    widgets::settings::video::UseHardwareAcceleration(m_context);

    // -----------------------------------------------------------------------------------------------------------------

    ImGui::PushFont(imguiData->fonts.sansSerif.bold, imguiData->fontSizes.large);
    ImGui::SeparatorText(TR("Áudio"));
    ImGui::PopFont();

    widgets::settings::audio::ThreadedSCSP(m_context);
}

} // namespace app::ui
