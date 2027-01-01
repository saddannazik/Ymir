#include "game_config_window.hpp"

#include <app/game_files.hpp>

#include <app/events/emu_event_factory.hpp>
#include <app/i18n.hpp>
#include <app/services/save_state_service.hpp>
#include <app/settings.hpp>
#include <app/ui/fonts/IconsMaterialSymbols.h>
#include <app/ui/theme.hpp>

#include <ymir/sys/saturn.hpp>

#include <fmt/format.h>

#include <algorithm>
#include <string>
#include <utility>
#include <vector>

namespace app::ui {

namespace {

    using Region = ymir::core::config::sys::Region;
    using PType = ymir::peripheral::PeripheralType;

    constexpr Region kRegions[] = {Region::Japan, Region::NorthAmerica, Region::EuropePAL, Region::AsiaNTSC};

    std::string ToUTF8(const std::filesystem::path &path) {
        const std::u8string u8 = path.u8string();
        return std::string(u8.begin(), u8.end());
    }

    const char *PeripheralLabel(int type) {
        switch (static_cast<PType>(type)) {
        case PType::None: return TR("Nenhum");
        case PType::ControlPad: return TR("Controle Saturn");
        case PType::AnalogPad: return TR("Controle 3D");
        case PType::ArcadeRacer: return "Arcade Racer";
        case PType::MissionStick: return "Mission Stick";
        case PType::VirtuaGun: return "Virtua Gun";
        case PType::ShuttleMouse: return "Shuttle Mouse";
        }
        return "?";
    }
    const char *CartLabel(int c) {
        switch (c) {
        case 0: return TR("Nenhum");
        case 1: return TR("RAM de 1 MB");
        case 2: return TR("RAM de 4 MB");
        case 3: return TR("Memória de backup");
        default: return "?";
        }
    }
    const char *RegionLabel(int r) {
        switch (r) {
        case 0: return TR("Japão");
        case 1: return TR("América do Norte");
        case 2: return TR("Europa");
        case 3: return TR("Ásia");
        default: return "?";
        }
    }
    const char *FilterLabel(int f) {
        switch (f) {
        case 0: return TR("Nenhum");
        case 1: return TR("Nítido");
        case 2: return TR("Suave");
        case 3: return "CRT";
        default: return "?";
        }
    }
    const char *OnOff(int v) {
        return v != 0 ? TR("Ligado") : TR("Desligado");
    }

} // namespace

GameConfigWindow::GameConfigWindow(SharedContext &context)
    : WindowBase(context) {
    m_windowConfig.name = "Configurar jogo";
    m_windowConfig.fixedCentered = true;
    m_windowConfig.flags = ImGuiWindowFlags_AlwaysAutoResize;
}

std::filesystem::path GameConfigWindow::FileFor(const std::filesystem::path &discPath) const {
    // Visionmir: found by the disc code too, when the game file has another name (e.g. on another PC)
    return game_files::Find(m_context.profile.GetPath(ProfilePath::BackupMemory) / "Config", discPath);
}

void GameConfigWindow::OpenFor(const std::filesystem::path &discPath) {
    if (discPath.empty()) {
        return;
    }
    m_target = discPath;
    m_edit = LoadGameConfig(FileFor(discPath));
    m_saved = m_edit;
    m_appliedNotice = false;
    Open = true;
    RequestFocus();
}

void GameConfigWindow::Sync() {
    const auto &current = m_context.state.loadedDiscImagePath;
    if (m_runningSynced && current == m_running) {
        return;
    }
    m_runningSynced = true;
    Restore();
    m_running = current;
    if (!current.empty()) {
        const GameConfig config = LoadGameConfig(FileFor(current));
        if (config.Any()) {
            Apply(config, true);
        }
    }
}

void GameConfigWindow::Apply(const GameConfig &config, bool reset) {
    auto &settings = m_context.serviceLocator.GetRequired<Settings>();
    Settings::GameOverrideOriginals originals{};

    for (size_t i = 0; i < config.portType.size(); ++i) {
        if (config.portType[i] >= 0) {
            originals.portTypes[i] = settings.input.ports[i].type.Get();
            settings.input.ports[i].type = static_cast<PType>(config.portType[i]);
        }
    }
    if (config.multitap >= 0) {
        originals.multitap = settings.input.multitap.Get();
        settings.input.multitap = config.multitap;
    }
    if (config.cartridge >= 0) {
        originals.cartridgeType = static_cast<int>(settings.cartridge.type);
        originals.dramCapacity = static_cast<int>(settings.cartridge.dram.capacity);
        switch (config.cartridge) {
        case 0: settings.cartridge.type = Settings::Cartridge::Type::None; break;
        case 1:
            settings.cartridge.type = Settings::Cartridge::Type::DRAM;
            settings.cartridge.dram.capacity = Settings::Cartridge::DRAM::Capacity::_8Mbit;
            break;
        case 2:
            settings.cartridge.type = Settings::Cartridge::Type::DRAM;
            settings.cartridge.dram.capacity = Settings::Cartridge::DRAM::Capacity::_32Mbit;
            break;
        case 3: settings.cartridge.type = Settings::Cartridge::Type::BackupRAM; break;
        default: break;
        }
        m_context.EnqueueEvent(events::emu::InsertCartridgeFromSettings());
    }
    if (config.region >= 0 && config.region < 4) {
        originals.autodetectRegion = settings.system.autodetectRegion.Get();
        originals.preferredRegionOrder = settings.system.preferredRegionOrder.Get();
        // The chosen region first, then the others in the order they had
        std::vector<Region> order{kRegions[config.region]};
        for (auto r : *originals.preferredRegionOrder) {
            if (r != kRegions[config.region]) {
                order.push_back(r);
            }
        }
        settings.system.autodetectRegion = true;
        settings.system.preferredRegionOrder = order;
        m_context.EnqueueEvent(
            events::emu::RunFunction([](SharedContext &ctx) { ctx.saturn.instance->AutodetectRegion(); }));
    }
    if (config.imageFilter >= 0) {
        originals.imageFilter = settings.video.imageFilter;
        settings.video.imageFilter = config.imageFilter;
    }
    if (config.scanlines >= 0) {
        originals.scanlinesEnabled = settings.video.scanlines.enabled;
        settings.video.scanlines.enabled = config.scanlines != 0;
    }
    if (config.scanlinesIntensity >= 0) {
        originals.scanlinesIntensity = settings.video.scanlines.intensity;
        settings.video.scanlines.intensity = std::clamp(config.scanlinesIntensity / 100.0f, 0.0f, 1.0f);
    }
    if (config.brightness >= 0) {
        originals.brightness = settings.video.brightness;
        settings.video.brightness = std::clamp(config.brightness / 100.0f, 0.5f, 1.5f);
    }
    if (config.contrast >= 0) {
        originals.contrast = settings.video.contrast;
        settings.video.contrast = std::clamp(config.contrast / 100.0f, 0.5f, 1.5f);
    }
    if (config.sh2Cache >= 0) {
        originals.emulateSH2Cache = settings.system.emulateSH2Cache;
        settings.system.emulateSH2Cache = config.sh2Cache != 0;
        m_context.EnqueueEvent(events::emu::SetEmulateSH2Cache(config.sh2Cache != 0));
    }
    if (config.cdSpeed >= 0) {
        originals.cdReadSpeed = settings.cdblock.readSpeedFactor.Get();
        settings.cdblock.readSpeedFactor = static_cast<uint8>(std::clamp(config.cdSpeed, 2, 200));
    }

    settings.gameOverrideOriginals = originals;
    m_applied = true;
    if (reset && config.NeedsReset()) {
        m_context.EnqueueEvent(events::emu::HardReset());
    }
}

void GameConfigWindow::Restore() {
    if (!m_applied) {
        return;
    }
    auto &settings = m_context.serviceLocator.GetRequired<Settings>();
    if (settings.gameOverrideOriginals) {
        const auto o = *settings.gameOverrideOriginals;
        settings.gameOverrideOriginals.reset();
        for (size_t i = 0; i < o.portTypes.size(); ++i) {
            if (o.portTypes[i]) {
                settings.input.ports[i].type = *o.portTypes[i];
            }
        }
        if (o.multitap) {
            settings.input.multitap = *o.multitap;
        }
        if (o.cartridgeType) {
            settings.cartridge.type = static_cast<Settings::Cartridge::Type>(*o.cartridgeType);
            if (o.dramCapacity) {
                settings.cartridge.dram.capacity = static_cast<Settings::Cartridge::DRAM::Capacity>(*o.dramCapacity);
            }
            m_context.EnqueueEvent(events::emu::InsertCartridgeFromSettings());
        }
        if (o.autodetectRegion) {
            settings.system.autodetectRegion = *o.autodetectRegion;
        }
        if (o.preferredRegionOrder) {
            settings.system.preferredRegionOrder = *o.preferredRegionOrder;
        }
        if (o.imageFilter) {
            settings.video.imageFilter = *o.imageFilter;
        }
        if (o.scanlinesEnabled) {
            settings.video.scanlines.enabled = *o.scanlinesEnabled;
        }
        if (o.scanlinesIntensity) {
            settings.video.scanlines.intensity = *o.scanlinesIntensity;
        }
        if (o.brightness) {
            settings.video.brightness = *o.brightness;
        }
        if (o.contrast) {
            settings.video.contrast = *o.contrast;
        }
        if (o.emulateSH2Cache) {
            settings.system.emulateSH2Cache = *o.emulateSH2Cache;
            m_context.EnqueueEvent(events::emu::SetEmulateSH2Cache(*o.emulateSH2Cache));
        }
        if (o.cdReadSpeed) {
            settings.cdblock.readSpeedFactor = *o.cdReadSpeed;
        }
    }
    m_applied = false;
}

void GameConfigWindow::PrepareWindow() {
    m_windowConfig.name = fmt::format("{}###game_config_window", TR("Configurar jogo"));
}

void GameConfigWindow::DrawContents() {
    auto &settings = m_context.serviceLocator.GetRequired<Settings>();
    const auto &palette = theme::Current();
    const ImGuiStyle &style = ImGui::GetStyle();
    const float fontSize = ImGui::GetFontSize();
    const auto orig = settings.gameOverrideOriginals; // the general values while a game's own settings are applied

    // ---- Header ----
    {
        const float boxH = fontSize * 4.4f;
        std::string title = ToUTF8(m_target.stem());
        if (drawCover) {
            const std::string t = drawCover(m_target, ImVec2(boxH * 0.75f, boxH));
            if (!t.empty()) {
                title = t;
            }
        }
        ImGui::SameLine(0.0f, fontSize * 0.8f);
        ImGui::BeginGroup();
        ImGui::Dummy(ImVec2(0.0f, (boxH - fontSize * 2.6f) * 0.5f));
        ImGui::PushFont(nullptr, style.FontSizeBase * 1.15f);
        ImGui::TextUnformatted(title.c_str());
        ImGui::PopFont();
        ImGui::TextDisabled("%s", TR("Só o que estiver diferente de \"Usar o padrão\" muda neste jogo. O resto segue as "
                                     "Configurações."));
        ImGui::EndGroup();
    }
    ImGui::Spacing();

    const float comboW = fontSize * 15.0f;
    const float labelW = fontSize * 9.0f;
    // One row: label + list. `value` is -1 (default) or one of `options`.
    auto row = [&](const char *id, const char *label, int &value, const std::string &defaultText,
                   const std::vector<std::pair<int, std::string>> &options) {
        ImGui::PushID(id);
        ImGui::AlignTextToFramePadding();
        ImGui::TextUnformatted(label);
        ImGui::SameLine(labelW);
        const bool changed = value >= 0;
        std::string preview = fmt::format(fmt::runtime(TR("Usar o padrão ({})")), defaultText);
        for (const auto &[v, text] : options) {
            if (v == value) {
                preview = text;
            }
        }
        if (changed) {
            ImGui::PushStyleColor(ImGuiCol_Border, palette.accent);
            ImGui::PushStyleColor(ImGuiCol_Text, palette.accent);
            ImGui::PushStyleVar(ImGuiStyleVar_FrameBorderSize, 1.5f);
        }
        ImGui::SetNextItemWidth(comboW);
        const bool open = ImGui::BeginCombo("##combo", preview.c_str());
        if (changed) {
            ImGui::PopStyleVar();
            ImGui::PopStyleColor(2);
        }
        if (open) {
            if (ImGui::Selectable(fmt::format(fmt::runtime(TR("Usar o padrão ({})")), defaultText).c_str(),
                                  value < 0)) {
                value = -1;
            }
            for (const auto &[v, text] : options) {
                if (ImGui::Selectable(text.c_str(), v == value)) {
                    value = v;
                }
            }
            ImGui::EndCombo();
        }
        ImGui::PopID();
    };
    // One row with a thin bar (percent). "Padrão" checked = -1 (the general value, shown in gray).
    auto sliderRow = [&](const char *id, const char *label, int &value, int defaultValue, int minV, int maxV) {
        ImGui::PushID(id);
        ImGui::AlignTextToFramePadding();
        ImGui::TextUnformatted(label);
        ImGui::SameLine(labelW);

        const float valueW = ImGui::CalcTextSize("150%").x;
        const float barW = comboW - valueW - style.ItemSpacing.x;
        const float barH = ImGui::GetFrameHeight();
        const ImVec2 pos = ImGui::GetCursorScreenPos();
        ImGui::InvisibleButton("##bar", ImVec2(barW, barH));
        const float radius = fontSize * 0.38f;
        const float x0 = pos.x + radius;
        const float x1 = pos.x + barW - radius;
        if (ImGui::IsItemActive()) {
            const float t = std::clamp((ImGui::GetIO().MousePos.x - x0) / std::max(1.0f, x1 - x0), 0.0f, 1.0f);
            value = minV + static_cast<int>(t * static_cast<float>(maxV - minV) + 0.5f);
        }
        const int now = std::clamp(value >= 0 ? value : defaultValue, minV, maxV);
        const bool pink = value >= 0;
        const float t = static_cast<float>(now - minV) / static_cast<float>(std::max(1, maxV - minV));
        const float cy = pos.y + barH * 0.5f;
        const float knobX = x0 + (x1 - x0) * t;
        const float thick = std::max(2.0f, fontSize * 0.18f);
        auto *dl = ImGui::GetWindowDrawList();
        const ImU32 trackCol = palette.light ? IM_COL32(0xE2, 0xE0, 0xD9, 255) : IM_COL32(0x40, 0x44, 0x52, 255);
        const ImU32 grayCol = palette.light ? IM_COL32(0xB5, 0xB3, 0xAB, 255) : IM_COL32(0x80, 0x84, 0x90, 255);
        const ImU32 fillCol = pink ? palette.accent : grayCol;
        dl->AddRectFilled(ImVec2(x0, cy - thick * 0.5f), ImVec2(x1, cy + thick * 0.5f), trackCol, thick);
        dl->AddRectFilled(ImVec2(x0, cy - thick * 0.5f), ImVec2(knobX, cy + thick * 0.5f), fillCol, thick);
        dl->AddCircleFilled(ImVec2(knobX, cy), ImGui::IsItemHovered() || ImGui::IsItemActive() ? radius * 1.15f : radius,
                            pink ? (ImGui::IsItemActive() ? palette.accentBright : palette.accent) : grayCol);

        ImGui::SameLine();
        const std::string text = fmt::format("{}%", now);
        ImGui::SetCursorPosX(ImGui::GetCursorPosX() + valueW - ImGui::CalcTextSize(text.c_str()).x);
        if (pink) {
            ImGui::PushStyleColor(ImGuiCol_Text, palette.accent);
        } else {
            ImGui::PushStyleColor(ImGuiCol_Text, ImGui::GetStyleColorVec4(ImGuiCol_TextDisabled));
        }
        ImGui::AlignTextToFramePadding();
        ImGui::TextUnformatted(text.c_str());
        ImGui::PopStyleColor();

        ImGui::SameLine();
        bool useDefault = value < 0;
        if (ImGui::Checkbox(TR("Padrão"), &useDefault)) {
            value = useDefault ? -1 : now;
        }
        ImGui::PopID();
    };
    auto section = [&](const char *id, const char *title, auto &&fn) {
        ImGui::PushStyleColor(ImGuiCol_ChildBg, palette.light ? IM_COL32_WHITE : palette.panel);
        ImGui::PushStyleVar(ImGuiStyleVar_ChildRounding, fontSize * 0.4f);
        const float checkW = ImGui::GetFrameHeight() + style.ItemInnerSpacing.x + ImGui::CalcTextSize(TR("Padrão")).x +
                             style.ItemSpacing.x;
        ImGui::BeginChild(id, ImVec2(labelW + comboW + checkW + style.WindowPadding.x * 2.0f + fontSize * 0.5f, 0.0f),
                          ImGuiChildFlags_Borders | ImGuiChildFlags_AutoResizeY | ImGuiChildFlags_AlwaysUseWindowPadding);
        ImGui::TextDisabled("%s", title);
        fn();
        ImGui::EndChild();
        ImGui::PopStyleVar();
        ImGui::PopStyleColor();
    };

    // General values (what "Usar o padrão" means)
    auto portDefault = [&](size_t i) {
        return orig && orig->portTypes[i] ? *orig->portTypes[i] : settings.input.ports[i].type.Get();
    };
    const int multitapDefault = orig && orig->multitap ? *orig->multitap : settings.input.multitap.Get();
    const int cartTypeDefault =
        orig && orig->cartridgeType ? *orig->cartridgeType : static_cast<int>(settings.cartridge.type);
    const int dramDefault =
        orig && orig->dramCapacity ? *orig->dramCapacity : static_cast<int>(settings.cartridge.dram.capacity);
    std::string cartDefault = TR("Nenhum");
    switch (static_cast<Settings::Cartridge::Type>(cartTypeDefault)) {
    case Settings::Cartridge::Type::DRAM:
        cartDefault = dramDefault == static_cast<int>(Settings::Cartridge::DRAM::Capacity::_8Mbit) ? CartLabel(1)
                                                                                                  : CartLabel(2);
        break;
    case Settings::Cartridge::Type::BackupRAM: cartDefault = CartLabel(3); break;
    case Settings::Cartridge::Type::ROM: cartDefault = "ROM"; break;
    default: break;
    }
    const bool autoRegion = orig && orig->autodetectRegion ? *orig->autodetectRegion
                                                           : settings.system.autodetectRegion.Get();
    const int filterDefault = orig && orig->imageFilter ? *orig->imageFilter : settings.video.imageFilter;
    const bool scanDefault = orig && orig->scanlinesEnabled ? *orig->scanlinesEnabled : settings.video.scanlines.enabled;
    const float scanIntDefault =
        orig && orig->scanlinesIntensity ? *orig->scanlinesIntensity : settings.video.scanlines.intensity;
    const float brightDefault = orig && orig->brightness ? *orig->brightness : settings.video.brightness;
    const float contrastDefault = orig && orig->contrast ? *orig->contrast : settings.video.contrast;
    const bool sh2Default = orig && orig->emulateSH2Cache ? *orig->emulateSH2Cache : settings.system.emulateSH2Cache;
    const int cdDefault = orig && orig->cdReadSpeed ? *orig->cdReadSpeed : settings.cdblock.readSpeedFactor.Get();

    std::vector<std::pair<int, std::string>> peripherals;
    for (PType t : {PType::ControlPad, PType::AnalogPad, PType::VirtuaGun, PType::ShuttleMouse, PType::ArcadeRacer,
                    PType::MissionStick, PType::None}) {
        peripherals.emplace_back(static_cast<int>(t), PeripheralLabel(static_cast<int>(t)));
    }

    ImGui::BeginGroup();
    section("##sec_controls", TR("CONTROLES"), [&] {
        row("p1", TR("Jogador 1"), m_edit.portType[0], PeripheralLabel(static_cast<int>(portDefault(0))), peripherals);
        row("p2", TR("Jogador 2"), m_edit.portType[1], PeripheralLabel(static_cast<int>(portDefault(1))), peripherals);
        row("mt", "Multitap", m_edit.multitap, multitapDefault != 0 ? TR("Ligado") : TR("Desligado"),
            {{0, TR("Desligado")}, {1, TR("Porta 2 (até 7 jogadores)")}});
    });
    section("##sec_cart", TR("CARTUCHO"), [&] {
        row("cart", TR("Cartucho"), m_edit.cartridge, cartDefault,
            {{0, CartLabel(0)}, {1, CartLabel(1)}, {2, CartLabel(2)}, {3, CartLabel(3)}});
    });
    section("##sec_region", TR("REGIÃO"), [&] {
        row("region", TR("Região preferida"), m_edit.region, autoRegion ? TR("Automática") : TR("Fixa"),
            {{0, RegionLabel(0)}, {1, RegionLabel(1)}, {2, RegionLabel(2)}, {3, RegionLabel(3)}});
    });
    ImGui::EndGroup();
    ImGui::SameLine();
    ImGui::BeginGroup();
    section("##sec_image", TR("IMAGEM"), [&] {
        row("filter", TR("Filtro"), m_edit.imageFilter, FilterLabel(filterDefault),
            {{0, FilterLabel(0)}, {1, FilterLabel(1)}, {2, FilterLabel(2)}, {3, FilterLabel(3)}});
        row("scan", "Scanlines", m_edit.scanlines, OnOff(scanDefault), {{0, OnOff(0)}, {1, OnOff(1)}});
        sliderRow("scanint", TR("Força das scanlines"), m_edit.scanlinesIntensity,
                  static_cast<int>(scanIntDefault * 100.0f + 0.5f), 0, 100);
        sliderRow("bright", TR("Brilho"), m_edit.brightness, static_cast<int>(brightDefault * 100.0f + 0.5f), 50, 150);
        sliderRow("contrast", TR("Contraste"), m_edit.contrast, static_cast<int>(contrastDefault * 100.0f + 0.5f), 50,
                  150);
    });
    section("##sec_adv", TR("AVANÇADO"), [&] {
        row("sh2", TR("Cache do SH-2"), m_edit.sh2Cache, OnOff(sh2Default), {{0, OnOff(0)}, {1, OnOff(1)}});
        row("cd", TR("Velocidade do CD"), m_edit.cdSpeed, fmt::format("{}x", cdDefault),
            {{2, "2x"}, {4, "4x"}, {8, "8x"}, {16, "16x"}});
    });
    ImGui::EndGroup();

    // ---- Notice ----
    const bool isRunning = !m_running.empty() && m_running == m_target;
    if (isRunning) {
        ImGui::PushStyleColor(ImGuiCol_Text, palette.light ? IM_COL32(0x8A, 0x60, 0x00, 255)
                                                           : IM_COL32(0xFF, 0xD3, 0x6A, 255));
        ImGui::TextUnformatted(TR("Com o jogo aberto, Cartucho, Região e Cache do SH-2 pedem um reset para valer. As "
                                  "outras mudam na hora."));
        ImGui::PopStyleColor();
    }

    // ---- Footer: Voltar tudo ao padrão | (Aplicado) ... Cancelar, Aplicar, Salvar ----
    ImGui::Spacing();
    if (ImGui::Button(TR("Voltar tudo ao padrão"))) {
        m_edit = GameConfig{};
    }
    const bool changed = !(m_edit == m_saved);
    if (changed) {
        m_appliedNotice = false;
    }
    if (m_appliedNotice) {
        ImGui::SameLine(0.0f, fontSize);
        ImGui::AlignTextToFramePadding();
        ImGui::TextColored(ImVec4(0.18f, 0.60f, 0.29f, 1.0f), "%s %s", ICON_MS_CHECK,
                           isRunning ? TR("Aplicado no jogo e salvo") : TR("Salvo"));
    }

    // Saves and, with the game being played, undoes the old settings and applies the new ones now (without a reset)
    auto applyNow = [&] {
        if (!SaveGameConfig(FileFor(m_target), m_edit)) {
            m_context.DisplayMessage(TR("Não foi possível salvar a configuração do jogo."));
            return false;
        }
        m_saved = m_edit;
        if (isRunning) {
            Restore();
            if (m_edit.Any()) {
                Apply(m_edit, false);
            }
        }
        return true;
    };

    const char *cancelLabel = TR("Cancelar");
    const char *applyLabel = TR("Aplicar");
    const char *saveLabel = TR("Salvar");
    const float buttonsW = ImGui::CalcTextSize(cancelLabel).x + ImGui::CalcTextSize(applyLabel).x +
                           ImGui::CalcTextSize(saveLabel).x + style.FramePadding.x * 6.0f + style.ItemSpacing.x * 2.0f;
    ImGui::SameLine(std::max(ImGui::GetCursorPosX() + style.ItemSpacing.x,
                             ImGui::GetWindowContentRegionMax().x - buttonsW));
    if (ImGui::Button(cancelLabel)) {
        Open = false;
    }
    ImGui::SameLine();
    ImGui::BeginDisabled(!changed);
    if (ImGui::Button(applyLabel)) {
        m_appliedNotice = applyNow();
    }
    ImGui::EndDisabled();
    ImGui::SetItemTooltip("%s", TR("Salva e aplica no jogo sem fechar a janela."));
    ImGui::SameLine();
    ImGui::PushStyleColor(ImGuiCol_Button, palette.accent);
    ImGui::PushStyleColor(ImGuiCol_ButtonHovered, palette.accentBright);
    ImGui::PushStyleColor(ImGuiCol_ButtonActive, palette.accent);
    ImGui::PushStyleColor(ImGuiCol_Text, IM_COL32_WHITE);
    const bool save = ImGui::Button(saveLabel);
    ImGui::PopStyleColor(4);
    if (save) {
        if (!changed || applyNow()) {
            Open = false;
        }
    }
}

} // namespace app::ui
