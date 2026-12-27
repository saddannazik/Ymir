#include "settings_widgets.hpp"

#include <app/i18n.hpp>
#include "common_widgets.hpp"

#include <app/imgui_data.hpp>
#include <app/settings.hpp>

#include <app/services/gfx/gfx_adapters.hpp>

#include <app/events/emu_event_factory.hpp>
#include <app/events/gui_event_factory.hpp>

#include <ymir/db/game_db.hpp>

#include <ymir/hw/cdblock/cdblock.hpp>

#include <fmt/format.h>

using namespace ymir;

namespace app::ui::widgets {

namespace settings::system {

    void EmulateSH2Cache(SharedContext &ctx) {
        const db::GameInfo *gameInfo = nullptr;
        {
            std::unique_lock lock{ctx.locks.disc};
            const auto &discHeader = ctx.saturn.GetDiscHeader();
            if (discHeader.IsValid()) {
                gameInfo = db::GetGameInfo(discHeader.productNumber, ctx.saturn.GetDiscHash());
            }
        }
        const bool forced =
            gameInfo != nullptr && BitmaskEnum(gameInfo->flags).AnyOf(db::GameInfo::Flags::ForceSH2Cache);

        auto &settings = ctx.serviceLocator.GetRequired<Settings>();
        bool emulateSH2Cache = settings.system.emulateSH2Cache || forced;
        if (forced) {
            ImGui::BeginDisabled();
        }
        if (settings.MakeDirty(ImGui::Checkbox(TR("Emular o cache do SH-2"), &emulateSH2Cache))) {
            ctx.EnqueueEvent(events::emu::SetEmulateSH2Cache(emulateSH2Cache));
            settings.system.emulateSH2Cache = emulateSH2Cache;
        }
        widgets::ExplanationTooltip("Ativa a emulação do cache dos processadores SH-2.\n"
                                    "Alguns poucos jogos precisam disso para funcionar direito.\n"
                                    "Reduz o desempenho em cerca de 10%.\n\n"
                                    "Ao ligar, o cache dos dois SH-2 é esvaziado.");
        if (forced) {
            const YmirImGuiData *imguiData = GetYmirImGuiData();
            ImGui::EndDisabled();
            ImGui::SameLine();
            ImGui::TextColored(imguiData->colors.notice, TR("Definido pelo jogo carregado"));
        }
    }

    void SH2ClockFactor(SharedContext &ctx) {
        const float paddingWidth = ImGui::GetStyle().FramePadding.x;
        const float itemSpacingWidth = ImGui::GetStyle().ItemSpacing.x;
        const float resetButtonWidth = ImGui::CalcTextSize("Restaurar").x + paddingWidth * 2;

        auto &settings = ctx.serviceLocator.GetRequired<Settings>();
        int factor = settings.system.sh2ClockFactor.Get();
        ImGui::AlignTextToFramePadding();
        ImGui::TextUnformatted(TR("Velocidade do SH-2"));
        widgets::ExplanationTooltip("ATENÇÃO: pode quebrar jogos, dessincronizar o som ou travar.\n"
                                    "Use com cuidado!\n"
                                    "\n"
                                    "Ajusta a velocidade dos processadores SH-2. Também afeta o SCU DSP e o VDP1.\n"
                                    "\n"
                                    "Acima de 100% pode reduzir lentidões em jogos pesados.\n"
                                    "Abaixo de 100% pode melhorar o desempenho em PCs mais fracos.");
        ImGui::SameLine();
        ImGui::SetNextItemWidth(-(resetButtonWidth + itemSpacingWidth));
        if (settings.MakeDirty(ImGui::SliderInt(
                "##sh2_clock_factor", &factor, app::config_defaults::system::kMinSH2ClockFactor,
                app::config_defaults::system::kMaxSH2ClockFactor, "%d%%", ImGuiSliderFlags_AlwaysClamp))) {
            settings.system.sh2ClockFactor = factor;
        }
        ImGui::SameLine();
        if (settings.MakeDirty(ImGui::Button(TR("Restaurar##sh2_clock_factor")))) {
            settings.system.sh2ClockFactor = app::config_defaults::system::kDefaultSH2ClockFactor;
        }
    }

} // namespace settings::system

namespace settings::video {

    void GraphicsBackendCombo(SharedContext &ctx) {
        auto &settings = ctx.serviceLocator.GetRequired<Settings>();
        auto &videoSettings = settings.video;
        ImGui::AlignTextToFramePadding();
        ImGui::TextUnformatted(TR("Sistema de vídeo:"));
        widgets::ExplanationTooltip(
            "Escolhe a API gráfica usada para desenhar a interface.\n"
            "Define quais recursos extras ficam disponíveis, como renderização pela placa de vídeo e shaders.\n"
            "\n"
            "A mudança vale na hora. Se o novo sistema de vídeo não iniciar, a opção volta sozinha para o último que funcionou.\n"
            ""
            "\n"
            "O SDL Renderer é uma opção de reserva e não tem recursos gráficos avançados.");
        ImGui::SameLine();
        if (ImGui::BeginCombo("##graphics_backend", gfx::GraphicsBackendName(videoSettings.graphicsBackend),
                              ImGuiComboFlags_HeightLarge | ImGuiComboFlags_WidthFitPreview)) {
            auto item = [&](gfx::Backend backend) {
                if (settings.MakeDirty(ImGui::Selectable(gfx::GraphicsBackendName(backend),
                                                         videoSettings.graphicsBackend == backend))) {
                    ctx.EnqueueEvent(events::gui::SwitchGraphicsBackend(backend, videoSettings.graphicsAdapter));
                }
            };
            for (gfx::Backend backend : gfx::kGraphicsBackends) {
                if (backend == gfx::Backend::Null) {
                    continue;
                }
                item(backend);
            }
            ImGui::EndCombo();
        }
    }

    void GraphicsAdapterCombo(SharedContext &ctx) {
        auto &settings = ctx.serviceLocator.GetRequired<Settings>();
        auto &videoSettings = settings.video;
        const gfx::Backend backend = videoSettings.graphicsBackend;

        ImGui::AlignTextToFramePadding();
        ImGui::TextUnformatted(TR("Placa de vídeo:"));
        ImGui::SameLine();
        if (backend == gfx::Backend::SDLRenderer) {
            ImGui::TextDisabled(TR("(indisponível no SDL Renderer)"));
        } else {
            std::vector<gfx::Adapter> adapters = gfx::GetGraphicsAdapters(backend);
            std::string currAdapter;
            if (adapters.empty()) {
                currAdapter = "(Nenhuma placa de vídeo detectada)";
            } else {
                currAdapter = adapters.front().ToString();
            }
            for (const gfx::Adapter &adapter : adapters) {
                if (adapter.id == videoSettings.graphicsAdapter) {
                    currAdapter = adapter.ToString();
                }
            }

            if (ImGui::BeginCombo("##graphics_adapter", currAdapter.c_str(),
                                  ImGuiComboFlags_HeightLarge | ImGuiComboFlags_WidthFitPreview)) {
                for (const gfx::Adapter &adapter : adapters) {
                    if (settings.MakeDirty(ImGui::Selectable(adapter.ToString().c_str(),
                                                             adapter.id == videoSettings.graphicsAdapter))) {
                        ctx.EnqueueEvent(events::gui::SwitchGraphicsBackend(backend, adapter.id));
                    }
                }
                ImGui::EndCombo();
            }
            ImGui::SameLine();
            if (ImGui::Button(TR("Atualizar##graphics_adapters"))) {
                gfx::RefreshGraphicsAdapters(backend);
            }
        }
    }

    void UseHardwareAcceleration(SharedContext &ctx) {
        auto &settings = ctx.serviceLocator.GetRequired<Settings>();
        auto &videoSettings = settings.video;
        bool isSoftwareRendered = false;
        // SDL uses the software VDP renderer backend
        isSoftwareRendered |= videoSettings.graphicsBackend == gfx::Backend::SDLRenderer;
#if YMIR_PLATFORM_HAS_VULKAN
        {
            // Vulkan uses the software VDP renderer backend
            const bool isVulkanRenderer = videoSettings.graphicsBackend == gfx::Backend::Vulkan;
            isSoftwareRendered |= isVulkanRenderer;
        }
#endif
        bool hwAccel = videoSettings.useHardwareAcceleration;
        if (isSoftwareRendered) {
            ImGui::BeginDisabled();
        }
        if (settings.MakeDirty(ImGui::Checkbox(TR("Usar a placa de vídeo para o VDP1/VDP2"), &hwAccel))) {
            videoSettings.useHardwareAcceleration = hwAccel;
            ctx.EnqueueEvent(events::emu::SwitchVDPRenderer());
        }
        widgets::ExplanationTooltip("Usa a placa de vídeo para acelerar o desenho do VDP1 e do VDP2.\n"
                                    "Melhora muito o desempenho e libera melhorias extras.\n"
                                    "\n"
                                    "OBS.: a aceleração por hardware ainda é EXPERIMENTAL. Podem aparecer bugs, instabilidade e problemas de desempenho."
                                    "");
        if (isSoftwareRendered) {
            widgets::WarningTooltip("Não suportado no sistema de vídeo atual");
            ImGui::EndDisabled();
        }
    }

    void DisplayRotation(SharedContext &ctx, bool newLine) {
        auto &settings = ctx.serviceLocator.GetRequired<Settings>();
        auto &videoSettings = settings.video;
        ImGui::PushID("##disp_rot");
        using Rot = Settings::Video::DisplayRotation;
        ImGui::AlignTextToFramePadding();
        ImGui::TextUnformatted(TR("Rotação da imagem:"));
        auto option = [&](const char *name, Rot value, bool sameLine = true) {
            if (sameLine) {
                ImGui::SameLine();
            }
            if (settings.MakeDirty(ImGui::RadioButton(name, videoSettings.rotation == value))) {
                videoSettings.rotation = value;
            }
        };
        option("Normal", Rot::Normal, !newLine);
        option("90\u00B0 horário", Rot::_90CW);
        option("180\u00B0", Rot::_180);
        option("90\u00B0 anti-horário", Rot::_90CCW);
        ImGui::PopID();
    }

    namespace swrenderer {

        void ThreadedVDP(SharedContext &ctx) {
            auto &settings = ctx.serviceLocator.GetRequired<Settings>();
            bool threadedVDP1 = settings.video.swRenderer.threadedVDP1;
            if (settings.MakeDirty(ImGui::Checkbox(TR("VDP1 em thread separada"), &threadedVDP1))) {
                ctx.EnqueueEvent(events::emu::EnableThreadedVDP1(threadedVDP1));
            }
            widgets::ExplanationTooltip("Desenha o VDP1 numa thread própria.\n"
                                        "Melhora um pouco o desempenho.\n"
                                        "Desligado, o VDP1 é desenhado junto com a emulação.");

            bool threadedVDP2 = settings.video.swRenderer.threadedVDP2;
            if (settings.MakeDirty(ImGui::Checkbox(TR("VDP2 em thread separada"), &threadedVDP2))) {
                ctx.EnqueueEvent(events::emu::EnableThreadedVDP2(threadedVDP2));
            }
            widgets::ExplanationTooltip(
                "Desenha o VDP2 numa thread própria.\n"
                "Melhora muito o desempenho e não parece causar problemas nos jogos.\n"
                "Desligado, o VDP2 é desenhado junto com a emulação.\n"
                "\n"
                "É MUITO recomendado deixar ligado; não há desvantagens conhecidas.");

            ImGui::Indent();
            {
                if (!threadedVDP2) {
                    ImGui::BeginDisabled();
                }

                bool threadedDeinterlacer = settings.video.swRenderer.threadedDeinterlacer;
                if (settings.MakeDirty(
                        ImGui::Checkbox(TR("Thread separada para o desentrelaçamento"), &threadedDeinterlacer))) {
                    ctx.EnqueueEvent(events::emu::EnableThreadedDeinterlacer(threadedDeinterlacer));
                }
                widgets::ExplanationTooltip(
                    "Com o VDP2 em thread separada e o desentrelaçamento ligados, faz o desentrelaçamento numa thread própria.\n"
                    ""
                    "Melhora bastante o desempenho em processadores com núcleos sobrando.\n"
                    "Para melhores resultados, use um processador de 4 núcleos ou mais.\n"
                    "\n"
                    "É MUITO recomendado deixar ligado se o seu processador atender aos requisitos.");

                if (!threadedVDP2) {
                    ImGui::EndDisabled();
                }
            }
            ImGui::Unindent();
        }

    } // namespace swrenderer

    namespace enhancements {

        void Deinterlace(SharedContext &ctx) {
            auto &settings = ctx.serviceLocator.GetRequired<Settings>();
            auto &videoSettings = settings.video;
            bool deinterlace = videoSettings.enhancements.deinterlace.Get();
            if (settings.MakeDirty(ImGui::Checkbox(TR("Desentrelaçar vídeo"), &deinterlace))) {
                videoSettings.enhancements.deinterlace = deinterlace;
            }
            widgets::ExplanationTooltip(
                "Ligado, os modos de alta resolução entrelaçados são mostrados em modo progressivo.\n"
                "Pesa bastante no desempenho nesses modos.\n"
                "É muito recomendado ligar junto \"VDP2 em thread separada\" e \"Thread separada para o desentrelaçamento\" para reduzir o impacto.\n"
                ""
                "Recomenda-se um processador de 4 núcleos ou mais.\n"
                "\n"
                "Pouquíssimos jogos podem mostrar defeitos gráficos com esta opção. Casos conhecidos:\n"
                ""
                ""
                "- True Pinball mostra a metade de baixo da mesa misturada com a de cima no alto da tela\n"
                ""
                "- Shienryuu e Pro-Pinball: The Web ficam com a imagem tremendo");
        }

        void TransparentMeshes(SharedContext &ctx) {
            auto &settings = ctx.serviceLocator.GetRequired<Settings>();
            auto &videoSettings = settings.video;
            bool transparentMeshes = videoSettings.enhancements.transparentMeshes.Get();
            if (settings.MakeDirty(ImGui::Checkbox(TR("Malhas transparentes"), &transparentMeshes))) {
                videoSettings.enhancements.transparentMeshes = transparentMeshes;
            }
            widgets::ExplanationTooltip(
                "Ligado, as malhas (padrões quadriculados) viram polígonos transparentes.");
        }

    } // namespace enhancements

} // namespace settings::video

namespace settings::audio {

    void InterpolationMode(SharedContext &ctx) {
        auto &settings = ctx.serviceLocator.GetRequired<Settings>();
        auto &audioSettings = settings.audio;

        using InterpMode = ymir::core::config::audio::SampleInterpolationMode;

        auto interpOption = [&](const char *name, InterpMode mode) {
            const std::string label = fmt::format("{}##sample_interp", name);
            ImGui::SameLine();
            if (settings.MakeDirty(ImGui::RadioButton(label.c_str(), audioSettings.interpolation == mode))) {
                audioSettings.interpolation = mode;
            }
        };

        ImGui::AlignTextToFramePadding();
        ImGui::TextUnformatted(TR("Interpolação:"));
        widgets::ExplanationTooltip("- Vizinho mais próximo: a mais leve, com som mais áspero.\n"
                                    "- Linear: igual ao hardware real, com som mais suave (padrão).");
        interpOption("Vizinho mais próximo", InterpMode::NearestNeighbor);
        interpOption("Linear", InterpMode::Linear);
    }

    std::string StepGranularityToString(uint32 stepGranularity) {
        const uint32 numSteps = 32u >> stepGranularity;
        return fmt::format("{} {}{}", numSteps, (numSteps != 1 ? "slots" : "slot"),
                           (numSteps == 32 ? " (1 sample)" : ""));
    }

    void StepGranularity(SharedContext &ctx) {
        const YmirImGuiData *imguiData = GetYmirImGuiData();
        auto &settings = ctx.serviceLocator.GetRequired<Settings>();
        auto &audioSettings = settings.audio;
        int stepGranularity = audioSettings.stepGranularity;

        if (ImGui::BeginTable("scsp_step_granularity", 2, ImGuiTableFlags_SizingStretchProp)) {
            ImGui::TableSetupColumn("Rótulo", ImGuiTableColumnFlags_WidthFixed, 200.0f * imguiData->displayScale);
            ImGui::TableSetupColumn("Valor", ImGuiTableColumnFlags_WidthStretch);

            ImGui::TableNextRow();
            if (ImGui::TableNextColumn()) {
                ImGui::AlignTextToFramePadding();
                ImGui::TextUnformatted(TR("Granularidade da emulação de áudio"));
                widgets::ExplanationTooltip(
                    "ATENÇÃO: esta opção pesa muito no desempenho!\n"
                    "\n"
                    "Aumentar faz o SCSP ser emulado em pedaços menores de tempo (até 32 vezes mais frequentes que o processamento por amostra), "
                    "derrubando o desempenho em troca de uma precisão "
                    "que não ajuda a grande maioria dos jogos comerciais.\n"
                    "\n"
                    "Nenhum jogo conhecido precisa disso. Deixe em 0, "
                    "a não ser que você desenvolva homebrew e precise dessa precisão extra."
                    "");
            }
            if (ImGui::TableNextColumn()) {
                ImGui::SetNextItemWidth(-1.0f);
                if (settings.MakeDirty(ImGui::SliderInt("##scsp_step_granularity", &stepGranularity, 0, 5, "%d",
                                                        ImGuiSliderFlags_AlwaysClamp))) {
                    audioSettings.stepGranularity = stepGranularity;
                }
            }
            ImGui::TableNextRow();
            if (ImGui::TableNextColumn()) {
                ImGui::AlignTextToFramePadding();
                ImGui::Text(TR("Tamanho do passo: %s"), StepGranularityToString(stepGranularity).c_str());
                widgets::ExplanationTooltip(
                    "A barra inteira representa uma amostra. O SCSP processa 32 slots por amostra, mostrados pelas divisões da barra.\n\n"
                    ""
                    "As cores indicam que parte da amostra é emulada em cada passo com a configuração atual. "
                    "Mais granularidade sincroniza melhor "
                    "o SCSP com o resto do sistema (mais precisão), mas reduz o desempenho por causa das trocas extras de contexto."
                    "");
            }
            if (ImGui::TableNextColumn()) {
                static constexpr ImU32 kGraphBackgroundColor = 0xAA253840;
                static constexpr ImU32 kGraphSliceFillColor = 0xE04AC3F7;
                static constexpr ImU32 kGraphSliceFillColorAlt = 0xE02193C4;
                static constexpr ImU32 kGraphSlotSeparatorColor = 0xE02A6F8C;

                const auto initBasePos = ImGui::GetCursorScreenPos();
                const auto totalAvail = ImGui::GetContentRegionAvail();
                const auto cellPadding = ImGui::GetStyle().CellPadding;
                const auto basePos = ImVec2(initBasePos.x, initBasePos.y + cellPadding.y);
                const auto avail = ImVec2(totalAvail.x, totalAvail.y - cellPadding.y * 2.0f);
                const float graphWidth = avail.x;
                const float graphHeight = ImGui::GetFrameHeight();
                const float sliceWidth = graphWidth / (1 << stepGranularity);
                const float slotWidth = graphWidth / 32.0f;
                const float sepThickness = 1.5f * imguiData->displayScale;

                auto *drawList = ImGui::GetWindowDrawList();

                drawList->AddRectFilled(basePos, ImVec2(basePos.x + graphWidth, basePos.y + graphHeight),
                                        kGraphBackgroundColor);
                for (uint32 i = 0; i < (1 << stepGranularity); ++i) {
                    const float xStart = basePos.x + i * sliceWidth;
                    const float xEnd = xStart + sliceWidth;
                    drawList->AddRectFilled(ImVec2(xStart, basePos.y), ImVec2(xEnd, basePos.y + graphHeight),
                                            (i & 1) ? kGraphSliceFillColorAlt : kGraphSliceFillColor);
                }
                for (uint32 i = 1; i < 32; ++i) {
                    const float x = basePos.x + i * slotWidth;
                    drawList->AddLine(ImVec2(x, basePos.y), ImVec2(x, basePos.y + graphHeight),
                                      kGraphSlotSeparatorColor, sepThickness);
                }

                ImGui::Dummy(ImVec2(graphWidth, graphHeight));
            }

            ImGui::EndTable();
        }
    }

    void ThreadedSCSP(SharedContext &ctx) {
        auto &settings = ctx.serviceLocator.GetRequired<Settings>();
        bool threadedSCSP = settings.audio.threadedSCSP;
        if (settings.MakeDirty(ImGui::Checkbox(TR("SCSP e CPU de som em thread separada"), &threadedSCSP))) {
            ctx.EnqueueEvent(events::emu::EnableThreadedSCSP(threadedSCSP));
        }
        widgets::ExplanationTooltip("Roda o SCSP e o MC68EC000 numa thread própria.\n"
                                    "Melhora o desempenho, mas perde precisão.\n"
                                    "Alguns poucos jogos podem quebrar com esta opção.\n"
                                    "\n"
                                    "OBS.: por causa do custo das threads, pode ficar mais lento com granularidades altas, dependendo do jogo."
                                    "");
    }

} // namespace settings::audio

namespace settings::cdblock {

    void CDReadSpeed(SharedContext &ctx) {
        auto &settings = ctx.serviceLocator.GetRequired<Settings>();
        auto &cdblockSettings = settings.cdblock;

        if (settings.cdblock.useLLE) {
            ImGui::BeginDisabled();
        }
        ImGui::AlignTextToFramePadding();
        ImGui::TextUnformatted(TR("Velocidade de leitura do CD"));
        widgets::ExplanationTooltip("Muda a velocidade máxima de leitura do drive de CD emulado.\n"
                                    "O padrão é 2x, igual ao drive do Saturn real.\n"
                                    "Velocidades maiores diminuem o carregamento, mas podem reduzir a compatibilidade.\n"
                                    "\n"
                                    "Indisponível com a emulação de baixo nível do bloco de CD.");

        ImGui::SameLine();
        ImGui::SetNextItemWidth(-1.0f);
        static constexpr uint8 kMinReadSpeed = 2u;
        static constexpr uint8 kMaxReadSpeed = 200u;
        uint8 readSpeed = cdblockSettings.readSpeedFactor;
        if (settings.MakeDirty(ImGui::SliderScalar("##read_speed", ImGuiDataType_U8, &readSpeed, &kMinReadSpeed,
                                                   &kMaxReadSpeed, "%ux", ImGuiSliderFlags_AlwaysClamp))) {
            cdblockSettings.readSpeedFactor = readSpeed;
        }
        if (settings.cdblock.useLLE) {
            ImGui::EndDisabled();
        }
    }

    void CDBlockLLE(SharedContext &ctx) {
        auto &settings = ctx.serviceLocator.GetRequired<Settings>();
        auto &cdblockSettings = settings.cdblock;

        bool hasROMs;
        {
            std::unique_lock lock{ctx.locks.romManager};
            hasROMs = !ctx.romManager.GetCDBlockROMs().empty();
        }
        if (!hasROMs) {
            ImGui::BeginDisabled();
        }
        if (settings.MakeDirty(ImGui::Checkbox(TR("Emulação de baixo nível do bloco de CD"), &cdblockSettings.useLLE))) {
            ctx.EnqueueEvent(events::emu::SetCDBlockLLE(cdblockSettings.useLLE));
        }
        widgets::ExplanationTooltip("Escolhe entre emulação de alto ou baixo nível do bloco de CD.\n"
                                    "Alto nível é mais rápido, mas menos compatível.\n"
                                    "Baixo nível é bem mais preciso, mas mais pesado e precisa de uma ROM do bloco de CD válida.\n"
                                    ""
                                    "\n"
                                    "Mudar esta opção causa um reset completo.");
        if (!hasROMs) {
            const YmirImGuiData *imguiData = GetYmirImGuiData();
            ImGui::EndDisabled();
            ImGui::TextColored(imguiData->colors.warn,
                               TR("Nenhuma ROM do bloco de CD encontrada. A emulação de baixo nível não pode ser ligada."));
        }
    }

} // namespace settings::cdblock

} // namespace app::ui::widgets
